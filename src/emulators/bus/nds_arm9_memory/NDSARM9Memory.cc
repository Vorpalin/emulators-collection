#include "emulators/bus/nds_arm9_memory/NDSARM9Memory.hh"

NDSARM9MemoryFault::NDSARM9MemoryFault(uint32_t address, bool instruction,
                                     bool write)
    : std::runtime_error("ARM946E-S MPU access violation"),
      address_(address), instruction_(instruction), write_(write) {}

NDSARM9Memory::NDSARM9Memory(NDSBus& bus, NDSCP15& cp15)
    : bus_(bus), cp15_(cp15) {
  cp15_.setWriteBufferDrain([this] { drainWriteBuffer(); });
  cp15_.setCacheMaintenance([this](uint8_t crm, uint8_t opcode2, uint32_t address) {
    cacheMaintenance(crm, opcode2, address);
  });
  cp15_.setResetMemoryState([this] { reset(); });
  reset();
}

NDSARM9Memory::~NDSARM9Memory() {
  cp15_.setWriteBufferDrain({});
  cp15_.setCacheMaintenance({});
  cp15_.setResetMemoryState({});
}

void NDSARM9Memory::enqueueWrite(uint32_t address, uint32_t value, uint8_t size) {
  if (writeBufferSize_ == writeBuffer_.size()) drainWriteBuffer();
  writeBuffer_[writeBufferSize_++] = {address, value, size};
}

void NDSARM9Memory::drainWriteBuffer() {
  for (std::size_t i = 0; i < writeBufferSize_; ++i) {
    const auto& write = writeBuffer_[i];
    if (write.size == 1u)
      bus_.write8(NDSBus::Cpu::Arm9, write.address, static_cast<uint8_t>(write.value));
    else if (write.size == 2u)
      bus_.write16(NDSBus::Cpu::Arm9, write.address, static_cast<uint16_t>(write.value));
    else
      bus_.write32(NDSBus::Cpu::Arm9, write.address, write.value);
  }
  writeBufferSize_ = 0;
}

void NDSARM9Memory::reset() {
  instructionCache_.fill({});
  dataCache_.fill({});
  writeBuffer_.fill({});
  writeBufferSize_ = 0;
  dataReplacement_.fill(0);
  instructionReplacement_.fill(0);
  replacementLfsr_ = 0x1ACEB00Du;
}

NDSARM9Memory::CacheLine& NDSARM9Memory::getCacheLine(
    CacheLine* cache, std::size_t setCount, uint32_t address,
    bool instruction, bool privileged) {
  const uint32_t lineAddress = address & ~31u;
  const std::size_t set = (lineAddress >> 5u) % setCount;
  const uint32_t tag = lineAddress / (32u * setCount);
  CacheLine* first = cache + set * 4u;
  const uint32_t lockdown =
      instruction ? cp15_.instructionLockdown() : cp15_.dataLockdown();
  const bool loadSegment = (lockdown & 0x80000000u) != 0u;
  const std::size_t firstWay = lockdown & 3u;
  CacheLine* selected = nullptr;
  for (std::size_t way = 0; way < 4u; ++way) {
    if (first[way].valid && first[way].tag == tag) {
      selected = &first[way];
      break;
    }
  }
  if (selected == nullptr) {
    if (loadSegment) {
      selected = &first[firstWay];
    } else {
      for (std::size_t way = firstWay; way < 4u; ++way) {
        if (!first[way].valid) {
          selected = &first[way];
          break;
        }
      }
      if (selected == nullptr) {
        std::size_t candidate = firstWay;
        if (cp15_.roundRobinReplacement()) {
          auto& next = instruction ? instructionReplacement_[set]
                                   : dataReplacement_[set];
          if (next < firstWay || next > 3u) next = static_cast<uint8_t>(firstWay);
          candidate = next;
          next = static_cast<uint8_t>(candidate == 3u ? firstWay : candidate + 1u);
        } else {
          // The ARM946E-S default is pseudo-random replacement. A small
          // deterministic xorshift generator keeps emulator runs repeatable.
          replacementLfsr_ ^= replacementLfsr_ << 13u;
          replacementLfsr_ ^= replacementLfsr_ >> 17u;
          replacementLfsr_ ^= replacementLfsr_ << 5u;
          const std::size_t available = 4u - firstWay;
          candidate = firstWay + (replacementLfsr_ % available);
        }
        selected = &first[candidate];
      }
      if (cp15_.roundRobinReplacement()) {
        auto& next = instruction ? instructionReplacement_[set]
                                 : dataReplacement_[set];
        if (next < firstWay || next > 3u)
          next = static_cast<uint8_t>(firstWay);
        if (selected != nullptr && selected->valid) {
          const std::size_t way = static_cast<std::size_t>(selected - first);
          next = static_cast<uint8_t>(way == 3u ? firstWay : way + 1u);
        } else if (selected != nullptr) {
          const std::size_t way = static_cast<std::size_t>(selected - first);
          next = static_cast<uint8_t>(way == 3u ? firstWay : way + 1u);
        }
      }
    }
    if (selected != nullptr && selected->valid && selected->dirtyHalves != 0u &&
        !instruction) {
      const uint32_t victimAddress =
          (selected->tag * static_cast<uint32_t>(setCount) +
           static_cast<uint32_t>(set)) * 32u;
      writeBack(*selected, victimAddress);
    }
    if (!instruction) drainWriteBuffer();
    // Fill transactionally: an MPU fault part-way through a line must
    // never leave a valid cache entry containing a mixture of old and new
    // bytes. The victim has already been written back, so invalidate it
    // until every byte of the replacement line has passed protection checks.
    selected->valid = false;
    std::array<uint8_t, 32> refill{};
    for (unsigned offset = 0; offset < refill.size(); ++offset) {
      const uint32_t current = lineAddress + offset;
      if (!cp15_.checkAccess(current, false, instruction, privileged))
        throw NDSARM9MemoryFault(current, instruction, false);
      uint8_t value = 0;
      const bool mapped = instruction
                              ? cp15_.readInstruction8(current, value)
                              : cp15_.readData8(current, value);
      if (!mapped) value = bus_.read8(NDSBus::Cpu::Arm9, current);
      refill[offset] = value;
    }
    selected->bytes = refill;
    selected->tag = tag;
    selected->dirtyHalves = 0u;
    selected->valid = true;
  }
  return *selected;
}

uint8_t NDSARM9Memory::readCachedByte(uint32_t address, bool instruction, bool privileged) const {
  constexpr std::size_t kInstructionSets = 64u;
  constexpr std::size_t kDataSets = 32u;
  auto* self = const_cast<NDSARM9Memory*>(this);
  CacheLine& line = self->getCacheLine(
      instruction ? self->instructionCache_.data() : self->dataCache_.data(),
      instruction ? kInstructionSets : kDataSets, address, instruction, privileged);
  return line.bytes[address & 31u];
}

void NDSARM9Memory::writeBack(CacheLine& line, uint32_t lineAddress) {
  // ARM946E-S tracks dirty state independently for each 16-byte half-line.
  for (unsigned half = 0; half < 2u; ++half) {
    if ((line.dirtyHalves & (1u << half)) == 0u) continue;
    for (unsigned word = 0; word < 4u; ++word) {
      const unsigned offset = half * 16u + word * 4u;
      const uint32_t value = uint32_t{line.bytes[offset]} |
          (uint32_t{line.bytes[offset + 1u]} << 8u) |
          (uint32_t{line.bytes[offset + 2u]} << 16u) |
          (uint32_t{line.bytes[offset + 3u]} << 24u);
      enqueueWrite(lineAddress + offset, value, 4u);
    }
  }
  line.dirtyHalves = 0u;
}

void NDSARM9Memory::writeCachedByte(uint32_t address, uint8_t value) {
  writeCachedTransfer(address, value, 1u);
}

void NDSARM9Memory::writeCachedTransfer(uint32_t address, uint32_t value,
                                        uint8_t size) {
  // A transfer crossing a cache-line boundary must be applied to both lines;
  // never wrap its trailing bytes back to offset zero of the first line.
  if ((address & 31u) + size > 32u) {
    for (unsigned byte = 0; byte < size; ++byte)
      writeCachedTransfer(address + byte,
                          static_cast<uint8_t>(value >> (byte * 8u)), 1u);
    return;
  }

  constexpr std::size_t kDataSets = 32u;
  const uint32_t lineAddress = address & ~31u;
  const std::size_t set = (lineAddress >> 5u) % kDataSets;
  const uint32_t tag = lineAddress / (32u * kDataSets);
  for (std::size_t way = 0; way < 4u; ++way) {
    CacheLine& line = dataCache_[set * 4u + way];
    if (!line.valid || line.tag != tag) continue;
    for (unsigned byte = 0; byte < size; ++byte) {
      const uint32_t current = address + byte;
      line.bytes[current & 31u] =
          static_cast<uint8_t>(value >> (byte * 8u));
      // Cacheable bufferable writes use write-back: retain the modified
    // bytes in the D-cache and mark the affected half-line dirty. The
    // write buffer is populated only when a dirty line is explicitly
    // cleaned or evicted, not on every store.
    if (cp15_.bufferable(current))
        line.dirtyHalves |=
            static_cast<uint8_t>(1u << ((current >> 4u) & 1u));
    }
    if (!cp15_.bufferable(address)) {
      // Cacheable, non-bufferable writes are write-through and immediate.
      if (size == 1u)
        bus_.write8(NDSBus::Cpu::Arm9, address, static_cast<uint8_t>(value));
      else if (size == 2u)
        bus_.write16(NDSBus::Cpu::Arm9, address, static_cast<uint16_t>(value));
      else
        bus_.write32(NDSBus::Cpu::Arm9, address, value);
    }
    return;
  }
  // ARM946E-S is allocate-on-read-miss: stores that miss the D-cache do
  // not allocate. Bufferable writes enter the FIFO; non-bufferable writes
  // bypass it and reach the external bus immediately.
  if (cp15_.bufferable(address)) {
    enqueueWrite(address, value, size);
  } else if (size == 1u) {
    bus_.write8(NDSBus::Cpu::Arm9, address, static_cast<uint8_t>(value));
  } else if (size == 2u) {
    bus_.write16(NDSBus::Cpu::Arm9, address, static_cast<uint16_t>(value));
  } else {
    bus_.write32(NDSBus::Cpu::Arm9, address, value);
  }
}

void NDSARM9Memory::cacheMaintenance(uint8_t crm, uint8_t opcode2,
                                     uint32_t value) {
  constexpr std::size_t kInstructionSets = 64u;
  constexpr std::size_t kDataSets = 32u;
  if (crm == 5u && opcode2 == 0u) {
    for (auto& line : instructionCache_) line.valid = false;
    return;
  }
  if (crm == 5u && opcode2 == 1u) {
    const std::size_t set = ((value & ~31u) >> 5u) % kInstructionSets;
    const uint32_t tag = (value & ~31u) / (32u * kInstructionSets);
    for (std::size_t way = 0; way < 4u; ++way) {
      auto& line = instructionCache_[set * 4u + way];
      if (line.valid && line.tag == tag) line.valid = false;
    }
    return;
  }
  if (crm == 13u && opcode2 == 1u) {
    if (cp15_.instructionCacheable(value))
      (void)readCachedByte(value & ~31u, true);
    return;
  }

  auto findDataLine = [&](std::size_t set, uint32_t tag) -> CacheLine* {
    for (std::size_t way = 0; way < 4u; ++way) {
      auto& line = dataCache_[set * 4u + way];
      if (line.valid && line.tag == tag) return &line;
    }
    return nullptr;
  };
  auto cleanLine = [&](CacheLine& line, uint32_t lineAddress,
                       bool invalidate) {
    if (line.dirtyHalves != 0u) writeBack(line, lineAddress);
    if (invalidate) line.valid = false;
  };

  // ARM946E-S c7,c6 operations invalidate without writing back dirty data.
  if (crm == 6u && opcode2 == 0u) {
    for (auto& line : dataCache_) {
      line.valid = false;
      line.dirtyHalves = 0u;
    }
    return;
  }
  if (crm == 6u && opcode2 == 1u) {
    const uint32_t lineAddress = value & ~31u;
    const std::size_t set = (lineAddress >> 5u) % kDataSets;
    const uint32_t tag = lineAddress / (32u * kDataSets);
    if (CacheLine* line = findDataLine(set, tag)) {
      line->valid = false;
      line->dirtyHalves = 0u;
    }
    return;
  }

  // Address-based clean (keep valid) and clean+flush (write back, invalidate).
  if ((crm == 10u || crm == 14u) && opcode2 == 1u) {
    const uint32_t lineAddress = value & ~31u;
    const std::size_t set = (lineAddress >> 5u) % kDataSets;
    const uint32_t tag = lineAddress / (32u * kDataSets);
    if (crm == 14u) drainWriteBuffer(); // ARM946E-S clean/invalidate erratum workaround
    if (CacheLine* line = findDataLine(set, tag))
      cleanLine(*line, lineAddress, crm == 14u);
    // Clean+invalidate is synchronous: do not expose an invalidated line
    // while its dirty data is still waiting in the write buffer.
    if (crm == 14u) drainWriteBuffer();
    return;
  }

  // Index/segment operations: Rd[31:30] selects one of four ways and
  // Rd[9:5] selects one of the 32 sets in the 4 KiB D-cache.
  if ((crm == 10u || crm == 14u) && opcode2 == 2u) {
    const std::size_t way = (value >> 30u) & 3u;
    const std::size_t set = (value >> 5u) & 0x1Fu;
    CacheLine& line = dataCache_[set * 4u + way];
    if (crm == 14u) drainWriteBuffer();
    if (line.valid) {
      const uint32_t lineAddress =
          (line.tag * static_cast<uint32_t>(kDataSets) +
           static_cast<uint32_t>(set)) * 32u;
      cleanLine(line, lineAddress, crm == 14u);
    }
    if (crm == 14u) drainWriteBuffer();
  }
}

uint8_t NDSARM9Memory::read8(uint32_t address, bool privileged) const {
  if (!cp15_.checkAccess(address, false, false, privileged))
    throw NDSARM9MemoryFault(address, false, false);
  uint8_t value = 0;
  if (cp15_.readData8(address, value)) return value;
  if (cp15_.dataCacheable(address)) return readCachedByte(address, false, privileged);
  if (cp15_.bufferable(address)) const_cast<NDSARM9Memory*>(this)->drainWriteBuffer();
  return bus_.read8(NDSBus::Cpu::Arm9, address);
}

uint16_t NDSARM9Memory::read16(uint32_t address, bool privileged) const {
  for (unsigned i = 0; i < 2; ++i)
    if (!cp15_.checkAccess(address + i, false, false, privileged))
      throw NDSARM9MemoryFault(address + i, false, false);
  uint8_t first = 0;
  uint8_t second = 0;
  const bool firstMapped = cp15_.readData8(address, first);
  const bool secondMapped = cp15_.readData8(address + 1u, second);
  if (!firstMapped && !secondMapped && cp15_.dataCacheable(address))
    return static_cast<uint16_t>(readCachedByte(address, false, privileged) |
        (uint16_t{readCachedByte(address + 1u, false, privileged)} << 8u));
  if (!firstMapped && !secondMapped) {
    if (cp15_.bufferable(address)) const_cast<NDSARM9Memory*>(this)->drainWriteBuffer();
    return bus_.read16(NDSBus::Cpu::Arm9, address);
  }
  if (!firstMapped) first = bus_.read8(NDSBus::Cpu::Arm9, address);
  if (!secondMapped) second = bus_.read8(NDSBus::Cpu::Arm9, address + 1u);
  return static_cast<uint16_t>(first | (uint16_t{second} << 8u));
}

uint32_t NDSARM9Memory::read32(uint32_t address, bool privileged) const {
  for (unsigned i = 0; i < 4; ++i)
    if (!cp15_.checkAccess(address + i, false, false, privileged))
      throw NDSARM9MemoryFault(address + i, false, false);
  uint8_t bytes[4]{};
  bool anyMapped = false;
  for (unsigned i = 0; i < 4; ++i) {
    const bool mapped = cp15_.readData8(address + i, bytes[i]);
    anyMapped |= mapped;
  }
  if (!anyMapped && cp15_.dataCacheable(address)) {
    uint32_t cached = 0;
    for (unsigned i = 0; i < 4; ++i)
      cached |= uint32_t{readCachedByte(address + i, false, privileged)} << (i * 8u);
    return cached;
  }
  if (!anyMapped) {
    if (cp15_.bufferable(address)) const_cast<NDSARM9Memory*>(this)->drainWriteBuffer();
    return bus_.read32(NDSBus::Cpu::Arm9, address);
  }

  uint32_t result = 0;
  for (unsigned i = 0; i < 4; ++i) {
    if (cp15_.readData8(address + i, bytes[i])) continue;
    bytes[i] = bus_.read8(NDSBus::Cpu::Arm9, address + i);
  }
  for (unsigned i = 0; i < 4; ++i)
    result |= uint32_t{bytes[i]} << (i * 8u);
  return result;
}

uint32_t NDSARM9Memory::fetch32(uint32_t address, bool privileged) const {
  for (unsigned i = 0; i < 4; ++i)
    if (!cp15_.checkAccess(address + i, false, true, privileged))
      throw NDSARM9MemoryFault(address + i, true, false);
  uint8_t value = 0;
  if (cp15_.readInstruction8(address, value)) {
    uint32_t result = value;
    for (unsigned i = 1; i < 4; ++i) {
      if (cp15_.readInstruction8(address + i, value)) {
        result |= uint32_t{value} << (i * 8u);
      } else {
        result |= uint32_t{bus_.read8(NDSBus::Cpu::Arm9, address + i)}
                  << (i * 8u);
      }
    }
    return result;
  }
  if (cp15_.instructionCacheable(address)) {
    uint32_t cached = 0;
    for (unsigned i = 0; i < 4; ++i)
      cached |= uint32_t{readCachedByte(address + i, true, privileged)} << (i * 8u);
    return cached;
  }
  return bus_.read32(NDSBus::Cpu::Arm9, address);
}

void NDSARM9Memory::write8(uint32_t address, uint8_t value, bool privileged) {
  if (!cp15_.checkAccess(address, true, false, privileged))
    throw NDSARM9MemoryFault(address, false, true);
  if (cp15_.writeData8(address, value)) return;
  if (cp15_.dataCacheable(address)) {
    writeCachedByte(address, value);
  } else if (cp15_.bufferable(address)) {
    enqueueWrite(address, value, 1u);
  } else {
    bus_.write8(NDSBus::Cpu::Arm9, address, value);
  }
}

void NDSARM9Memory::write16(uint32_t address, uint16_t value, bool privileged) {
  for (unsigned i = 0; i < 2; ++i)
    if (!cp15_.checkAccess(address + i, true, false, privileged))
      throw NDSARM9MemoryFault(address + i, false, true);
  uint8_t ignored = 0;
  const bool firstMapped = cp15_.readData8(address, ignored);
  const bool secondMapped = cp15_.readData8(address + 1u, ignored);
  if (!firstMapped && !secondMapped) {
    if (cp15_.dataCacheable(address)) {
      writeCachedTransfer(address, value, 2u);
    } else if (cp15_.bufferable(address)) {
      enqueueWrite(address, value, 2u);
    } else {
      bus_.write16(NDSBus::Cpu::Arm9, address, value);
    }
    return;
  }
  write8(address, static_cast<uint8_t>(value), privileged);
  write8(address + 1u, static_cast<uint8_t>(value >> 8u), privileged);
}

void NDSARM9Memory::write32(uint32_t address, uint32_t value, bool privileged) {
  for (unsigned i = 0; i < 4; ++i)
    if (!cp15_.checkAccess(address + i, true, false, privileged))
      throw NDSARM9MemoryFault(address + i, false, true);
  bool anyMapped = false;
  uint8_t ignored = 0;
  for (unsigned i = 0; i < 4; ++i)
    anyMapped |= cp15_.readData8(address + i, ignored);
  if (!anyMapped) {
    if (cp15_.dataCacheable(address)) {
      writeCachedTransfer(address, value, 4u);
    } else if (cp15_.bufferable(address)) {
      enqueueWrite(address, value, 4u);
    } else {
      bus_.write32(NDSBus::Cpu::Arm9, address, value);
    }
    return;
  }
  for (unsigned i = 0; i < 4; ++i)
    write8(address + i, static_cast<uint8_t>(value >> (i * 8u)), privileged);
}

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
}

NDSARM9Memory::~NDSARM9Memory() {
  cp15_.setWriteBufferDrain({});
  cp15_.setCacheMaintenance({});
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

void NDSARM9Memory::cacheMaintenance(uint8_t crm, uint8_t opcode2, uint32_t address) {
  // Until the data/instruction cache arrays are integrated, maintenance still
  // preserves the architecturally required ordering against buffered stores.
  // D-cache clean/flush and instruction prefetch/flush are otherwise no-ops.
  if (crm == 6u || crm == 10u) drainWriteBuffer();
  (void)opcode2;
  (void)address;
}

uint8_t NDSARM9Memory::read8(uint32_t address, bool privileged) const {
  if (!cp15_.checkAccess(address, false, false, privileged))
    throw NDSARM9MemoryFault(address, false, false);
  uint8_t value = 0;
  if (cp15_.readData8(address, value)) return value;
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
  if (!firstMapped && !secondMapped)
    return bus_.read16(NDSBus::Cpu::Arm9, address);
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
  if (!anyMapped) return bus_.read32(NDSBus::Cpu::Arm9, address);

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
  return bus_.read32(NDSBus::Cpu::Arm9, address);
}

void NDSARM9Memory::write8(uint32_t address, uint8_t value, bool privileged) {
  if (!cp15_.checkAccess(address, true, false, privileged))
    throw NDSARM9MemoryFault(address, false, true);
  if (!cp15_.writeData8(address, value))
    bus_.write8(NDSBus::Cpu::Arm9, address, value);
}

void NDSARM9Memory::write16(uint32_t address, uint16_t value, bool privileged) {
  for (unsigned i = 0; i < 2; ++i)
    if (!cp15_.checkAccess(address + i, true, false, privileged))
      throw NDSARM9MemoryFault(address + i, false, true);
  uint8_t ignored = 0;
  const bool firstMapped = cp15_.readData8(address, ignored);
  const bool secondMapped = cp15_.readData8(address + 1u, ignored);
  if (!firstMapped && !secondMapped) {
    bus_.write16(NDSBus::Cpu::Arm9, address, value);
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
    bus_.write32(NDSBus::Cpu::Arm9, address, value);
    return;
  }
  for (unsigned i = 0; i < 4; ++i)
    write8(address + i, static_cast<uint8_t>(value >> (i * 8u)), privileged);
}

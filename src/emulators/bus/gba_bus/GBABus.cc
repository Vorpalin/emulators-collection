#include "emulators/bus/gba_bus/GBABus.hh"

#include <algorithm>
#include <stdexcept>

GBABus::GBABus() {
  cpu_.setMemoryCallbacks([this](uint32_t a) { return read8(a); },
                          [this](uint32_t a) { return read32(a); },
                          [this](uint32_t a, uint8_t v) { write8(a, v); },
                          [this](uint32_t a, uint32_t v) { write32(a, v); },
                          [this](uint32_t a) { return read16(a); },
                          [this](uint32_t a, uint16_t v) { write16(a, v); });
  cpu_.setInternalCycleCallback(
      [this](unsigned cycles) { advanceInternalCycles(cycles); });
  cpu_.setSoftwareInterruptHandler([this](uint32_t comment) {
    if (biosLoaded_) return false;
    // Without firmware the exception vector is empty: unimplemented calls
    // (mostly the BIOS sound driver) are ignored instead.
    hle_.softwareInterrupt(comment);
    biosLatch_ = 0xE3A02004u;
    return true;
  });
  reset();
}

bool GBABus::loadBios(const uint8_t* data, std::size_t size) {
  if (data == nullptr || size != kBiosSize) return false;
  std::copy_n(data, size, bios_.begin());
  biosLoaded_ = true;
  return true;
}

bool GBABus::loadRom(const uint8_t* data, std::size_t size, SaveType type) {
  if (data == nullptr || size == 0 || size > 0x02000000) return false;
  rom_.assign(data, data + size);
  saveType_ = type;
  std::size_t saveSize = 0;
  switch (type) {
    case SaveType::kNone:
      saveSize = 0;
      break;
    case SaveType::kSram:
      saveSize = 0x8000;
      break;
    case SaveType::kFlash64K:
      saveSize = 0x10000;
      break;
    case SaveType::kFlash128K:
      saveSize = 0x20000;
      break;
    case SaveType::kEeprom512B:
      saveSize = 0x200;
      break;
    case SaveType::kEeprom8K:
    case SaveType::kEepromAuto:
      saveSize = 0x2000;
      break;
  }
  save_.assign(saveSize, 0xFF);
  saveDirty_ = false;
  reset();
  return true;
}

bool GBABus::restoreMemory(const uint8_t* ewram, std::size_t ewramSize,
                           const uint8_t* iwram, std::size_t iwramSize,
                           const uint8_t* vram, std::size_t vramSize,
                           const uint8_t* palette, std::size_t paletteSize,
                           const uint8_t* oam, std::size_t oamSize) {
  if (!ewram || !iwram || !vram || !palette || !oam ||
      ewramSize != ewram_.size() || iwramSize != iwram_.size() ||
      vramSize != vram_.size() || paletteSize != palette_.size() ||
      oamSize != oam_.size())
    return false;
  std::copy_n(ewram, ewramSize, ewram_.begin());
  std::copy_n(iwram, iwramSize, iwram_.begin());
  std::copy_n(vram, vramSize, vram_.begin());
  std::copy_n(palette, paletteSize, palette_.begin());
  std::copy_n(oam, oamSize, oam_.begin());
  return true;
}

bool GBABus::restoreIo(const uint8_t* data, std::size_t size) {
  if (data == nullptr || size != io_.size()) return false;
  std::copy_n(data, size, io_.begin());
  updateInterruptLines();
  return true;
}

bool GBABus::loadSaveData(const uint8_t* data, std::size_t size) {
  if (size != save_.size() || (size != 0 && data == nullptr)) return false;
  if (size != 0) std::copy_n(data, size, save_.begin());
  saveDirty_ = false;
  return true;
}

bool GBABus::consumeSaveDirty() {
  const bool dirty = saveDirty_;
  saveDirty_ = false;
  return dirty;
}

bool GBABus::configureEepromFromDmaCount(unsigned count) {
  if (saveType_ != SaveType::kEepromAuto &&
      saveType_ != SaveType::kEeprom512B && saveType_ != SaveType::kEeprom8K)
    return false;
  SaveType detected = saveType_;
  if (count == 9u || count == 73u)
    detected = SaveType::kEeprom512B;
  else if (count == 17u || count == 81u)
    detected = SaveType::kEeprom8K;
  else
    return false;
  const std::size_t capacity =
      detected == SaveType::kEeprom8K ? 0x2000u : 0x200u;
  if (save_.size() != capacity) save_.resize(capacity, 0xFFu);
  saveType_ = detected;
  eepromInput_.clear();
  eepromOutput_.clear();
  eepromOutputBit_ = 0;
  return true;
}

void GBABus::reset() {
  ewram_.fill(0);
  iwram_.fill(0);
  io_.fill(0);
  timerReload_.fill(0);
  setKeyInput(0x03FFu);
  palette_.fill(0);
  vram_.fill(0);
  oam_.fill(0);
  openBus_ = 0;
  // What a protected BIOS read returns right after the BIOS start-up.
  biosLatch_ = 0xE129F000u;
  cpuHalted_ = false;
  if (!biosLoaded_) GBABios::installStub(bios_);
  flashIdMode_ = false;
  flashCommandState_ = 0;
  flashBank_ = 0;
  flashEraseArmed_ = false;
  eepromInput_.clear();
  eepromOutput_.clear();
  eepromOutputBit_ = 0;
  accessCycles_ = 0;
  for (unsigned i = 0; i < 2; ++i) clearSoundFifo(i);
  cpu_.setIrqLine(false);
  cpu_.setFiqLine(false);
  lastAccessAddress_ = 0;
  lastAccessRegion_ = 0xFFFFFFFFu;
  lastAccessWidth_ = 0;
  hasLastAccess_ = false;
  cpu_.reset();
}

void GBABus::advanceInternalCycles(unsigned cycles) {
  if (cycleCallback_ && cycles != 0u) cycleCallback_(cycles);
}

void GBABus::step() {
  if (cpuHalted_) {
    if ((io16(0x200u) & io16(0x202u)) == 0) {
      accessCycles_ += 16u;
      advanceInternalCycles(16u);
      return;
    }
    cpuHalted_ = false;
  }
  const uint32_t before = cpu_.reg(ARM7TDMI::kPc);
  cpu_.step();
  if (!biosLoaded_) {
    // Protected BIOS reads expose the last word the firmware prefetched.
    const uint32_t after = cpu_.reg(ARM7TDMI::kPc);
    if (after >= 0x18u && after < 0x30u)
      biosLatch_ = 0xE25EF004u;  // Inside the IRQ dispatcher.
    else if (before == 0x2Cu)
      biosLatch_ = 0xE55EC002u;  // Just returned from an interrupt.
  }
  // The CPU reports redirects explicitly: comparing the destination PC with
  // the sequential address is insufficient for a branch whose target happens
  // to be the very next instruction.
  if (cpu_.lastStepFlushedPipeline()) invalidateSequentialAccess();
}

uint16_t GBABus::io16(uint32_t offset) const {
  if (offset + 1u >= io_.size()) return 0;
  return static_cast<uint16_t>(io_[offset] |
                               (uint16_t{io_[offset + 1u]} << 8u));
}

uint32_t GBABus::io32(uint32_t offset) const {
  return uint32_t{io16(offset)} | (uint32_t{io16(offset + 2u)} << 16u);
}

void GBABus::pokeIo16(uint32_t offset, uint16_t value) {
  if (offset + 1u >= io_.size()) return;
  io_[offset] = static_cast<uint8_t>(value);
  io_[offset + 1u] = static_cast<uint8_t>(value >> 8u);
}

void GBABus::setDisplayStatus(uint16_t line, uint16_t flags) {
  pokeIo16(0x004u, static_cast<uint16_t>((io16(0x004u) & ~7u) | (flags & 7u)));
  pokeIo16(0x006u, line);
}

uint32_t GBABus::rotateRight(uint32_t value, unsigned amount) {
  amount &= 31u;
  return amount == 0 ? value : (value >> amount) | (value << (32u - amount));
}

unsigned GBABus::soundFifoLevel(unsigned fifo) const {
  if (fifo >= 2) throw std::out_of_range("GBA sound FIFO index");
  return soundFifoCount_[fifo];
}

int8_t GBABus::popSoundFifo(unsigned fifo) {
  if (fifo >= 2) throw std::out_of_range("GBA sound FIFO index");
  if (soundFifoCount_[fifo] == 0) return 0;
  const int8_t value = soundFifos_[fifo][soundFifoRead_[fifo]];
  soundFifoRead_[fifo] = (soundFifoRead_[fifo] + 1u) & 31u;
  --soundFifoCount_[fifo];
  return value;
}

void GBABus::clearSoundFifo(unsigned fifo) {
  if (fifo >= 2) throw std::out_of_range("GBA sound FIFO index");
  soundFifoRead_[fifo] = soundFifoWrite_[fifo] = soundFifoCount_[fifo] = 0;
}

GBABus::SoundFifoState GBABus::soundFifoState() const {
  return {soundFifos_, soundFifoRead_, soundFifoWrite_, soundFifoCount_};
}

bool GBABus::restoreSoundFifoState(const SoundFifoState& state) {
  for (unsigned i = 0; i < 2; ++i)
    if (state.read[i] >= 32u || state.write[i] >= 32u || state.count[i] > 32u)
      return false;
  soundFifos_ = state.data;
  soundFifoRead_ = state.read;
  soundFifoWrite_ = state.write;
  soundFifoCount_ = state.count;
  return true;
}

void GBABus::setKeyInput(uint16_t activeLowKeys) {
  io_[0x130u] = static_cast<uint8_t>(activeLowKeys);
  io_[0x131u] = static_cast<uint8_t>(activeLowKeys >> 8u);
}

uint16_t GBABus::timerReload(unsigned index) const {
  if (index >= timerReload_.size()) throw std::out_of_range("GBA timer index");
  return timerReload_[index];
}

void GBABus::setTimerCounter(unsigned index, uint16_t value) {
  if (index >= timerReload_.size()) throw std::out_of_range("GBA timer index");
  const std::size_t offset = 0x100u + index * 4u;
  io_[offset] = static_cast<uint8_t>(value);
  io_[offset + 1u] = static_cast<uint8_t>(value >> 8u);
}

void GBABus::restoreTimerReload(const std::array<uint16_t, 4>& values) {
  timerReload_ = values;
}

void GBABus::updateInterruptLines() {
  const uint16_t flags =
      static_cast<uint16_t>(io_[0x202u] | (uint16_t{io_[0x203u]} << 8u));
  const uint16_t enabled =
      static_cast<uint16_t>(io_[0x200u] | (uint16_t{io_[0x201u]} << 8u));
  cpu_.setIrqLine((io_[0x208u] & 1u) != 0 && (flags & enabled) != 0);
  cpu_.setFiqLine(false);
}

void GBABus::requestInterrupt(uint16_t mask) {
  const uint16_t flags =
      static_cast<uint16_t>(io_[0x202u] | (uint16_t{io_[0x203u]} << 8u));
  const uint16_t next = static_cast<uint16_t>(flags | mask);
  io_[0x202u] = static_cast<uint8_t>(next);
  io_[0x203u] = static_cast<uint8_t>(next >> 8u);
  updateInterruptLines();
}

uint8_t GBABus::readMapped8(uint32_t address) {
  if (address < 0x00004000u) {
    if (cpu_.reg(ARM7TDMI::kPc) < 0x00004000u) {
      const uint8_t value = bios_[address];
      return value;
    }
    return static_cast<uint8_t>(biosLatch_ >> ((address & 3u) * 8u));
  }
  if (address >= 0x02000000u && address < 0x03000000u)
    return ewram_[(address - 0x02000000u) & 0x3FFFFu];
  if (address >= 0x03000000u && address < 0x04000000u)
    return iwram_[(address - 0x03000000u) & 0x7FFFu];
  if (address >= 0x04000000u && address < 0x04000400u)
    return io_[address - 0x04000000u];
  if (address >= 0x05000000u && address < 0x06000000u)
    return palette_[(address - 0x05000000u) & 0x3FFu];
  if (address >= 0x06000000u && address < 0x07000000u) {
    uint32_t offset = (address - 0x06000000u) & 0x1FFFFu;
    if (offset >= 0x18000u) offset -= 0x8000u;
    return vram_[offset];
  }
  if (address >= 0x07000000u && address < 0x08000000u)
    return oam_[(address - 0x07000000u) & 0x3FFu];
  if ((saveType_ == SaveType::kEeprom512B || saveType_ == SaveType::kEeprom8K ||
       saveType_ == SaveType::kEepromAuto) &&
      address >= 0x0DFFFF00u && address < 0x0E000000u)
    return readEepromBit();
  if (address >= 0x08000000u && address < 0x0E000000u) {
    if (rom_.empty()) return 0xFF;
    // Three 32 MiB mirrors (one per wait-state setting).
    const uint32_t offset = address & 0x01FFFFFFu;
    if (offset < rom_.size()) return rom_[offset];
    // Past the end, the multiplexed bus returns the halfword address.
    return static_cast<uint8_t>((offset >> 1u) >> ((offset & 1u) * 8u));
  }
  if (address >= 0x0E000000u && address < 0x10000000u)
    return readSave(0x0E000000u | (address & 0xFFFFu));
  return static_cast<uint8_t>(openBus_ >> ((address & 3u) * 8u));
}

void GBABus::notifyVideoWrite(uint32_t address) {
  const bool displayRegister = address >= 0x04000000u && address < 0x04000060u;
  const bool videoMemory = address >= 0x05000000u && address < 0x08000000u;
  if (videoWriteCallback_ && (displayRegister || videoMemory))
    videoWriteCallback_();
}

void GBABus::writeMapped8(uint32_t address, uint8_t value) {
  notifyVideoWrite(address);
  if (address >= 0x04000000u && address < 0x04000400u) {
    const uint32_t offset = address - 0x04000000u;
    if ((offset >= 0x00A0u && offset <= 0x00A7u) || offset == 0x0130u ||
        offset == 0x0131u || offset == 0x0006u || offset == 0x0007u)
      return;  // KEYINPUT and VCOUNT are read-only.
    if (offset == 0x0202u || offset == 0x0203u) {
      io_[offset] = static_cast<uint8_t>(io_[offset] & ~value);  // IF is W1C.
      updateInterruptLines();
      return;
    }
    if (offset == 0x0004u) {
      io_[offset] =
          static_cast<uint8_t>((io_[offset] & 0xC7u) | (value & 0x38u));
      return;
    }
    if (offset == 0x0301u) {
      cpuHalted_ = true;  // HALTCNT (STOP is treated like HALT).
      return;
    }
    const bool dmaEnabled =
        offset >= 0xBBu && offset <= 0xDFu && (offset - 0xBBu) % 12u == 0u &&
        (io_[offset] & 0x80u) == 0u && (value & 0x80u) != 0u;
    io_[offset] = value;
    if (dmaEnabled && dmaEnableCallback_)
      dmaEnableCallback_((offset - 0xBBu) / 12u);
    if (offset == 0x0083u && (value & 0x08u)) clearSoundFifo(0);
    if (offset == 0x0083u && (value & 0x80u)) clearSoundFifo(1);
    if (offset == 0x0200u || offset == 0x0201u || offset == 0x0208u)
      updateInterruptLines();
    if (offset >= 0x0100u && offset < 0x0110u &&
        ((offset - 0x0100u) & 3u) < 2u) {
      const unsigned timer = (offset - 0x0100u) / 4u;
      const unsigned shift = ((offset - 0x0100u) & 1u) * 8u;
      timerReload_[timer] =
          static_cast<uint16_t>((timerReload_[timer] & ~(0xFFu << shift)) |
                                (uint16_t{value} << shift));
    }
  } else if (address >= 0x02000000u && address < 0x03000000u) {
    ewram_[(address - 0x02000000u) & 0x3FFFFu] = value;
  } else if (address >= 0x03000000u && address < 0x04000000u) {
    iwram_[(address - 0x03000000u) & 0x7FFFu] = value;
  } else if (address >= 0x05000000u && address < 0x06000000u) {
    const auto offset = (address - 0x05000000u) & 0x3FEu;
    palette_[offset] = value;
    palette_[offset + 1u] = value;
  } else if (address >= 0x06000000u && address < 0x07000000u) {
    uint32_t offset = (address - 0x06000000u) & 0x1FFFFu;
    if (offset >= 0x18000u) offset -= 0x8000u;
    offset &= 0x1FFFEu;
    vram_[offset] = value;
    vram_[offset + 1u] = value;
  } else if (address >= 0x07000000u && address < 0x08000000u) {
    // OAM ignores byte writes; halfword/word writes are handled by the bus.
  } else if ((saveType_ == SaveType::kEeprom512B ||
              saveType_ == SaveType::kEeprom8K ||
              saveType_ == SaveType::kEepromAuto) &&
             address >= 0x0DFFFF00u && address < 0x0E000000u) {
    writeEepromBit(value & 1u);
  } else if (address >= 0x0E000000u && address < 0x10000000u) {
    address = 0x0E000000u | (address & 0xFFFFu);
    writeSave(address, value);
  }
}

unsigned GBABus::chargeAccess(uint32_t address, unsigned width) {
  const unsigned beats = width == 4u ? 2u : 1u;
  unsigned total = 0;
  for (unsigned beat = 0; beat < beats; ++beat) {
    const uint32_t current = address + beat * 2u;
    const uint32_t region = current >> 24u;
    // WS0, WS1 and WS2 each span two 16 MiB windows. Sequential transfers
    // remain sequential when they cross the 08/09, 0A/0B or 0C/0D boundary,
    // but never when they cross into a different wait-state bank.
    const uint32_t sequenceRegion = region == 0x08u || region == 0x09u   ? 0x08u
                                    : region == 0x0Au || region == 0x0Bu ? 0x0Au
                                    : region == 0x0Cu || region == 0x0Du
                                        ? 0x0Cu
                                        : region;
    const bool sequential = hasLastAccess_ &&
                            lastAccessRegion_ == sequenceRegion &&
                            lastAccessAddress_ + lastAccessWidth_ == current;
    unsigned cost = 1;
    if (region == 0x02u) {
      cost = 3;
    } else if (region >= 0x08u && region <= 0x0Du) {
      const uint16_t waitcnt =
          static_cast<uint16_t>(io_[0x204u] | (uint16_t{io_[0x205u]} << 8u));
      const unsigned bank = region <= 0x09u ? 0u : region <= 0x0Bu ? 1u : 2u;
      constexpr unsigned firstShift[3] = {2u, 5u, 8u};
      constexpr unsigned seqShift[3] = {4u, 7u, 10u};
      constexpr unsigned firstCycles[4] = {4u, 3u, 2u, 8u};
      const unsigned first = firstCycles[(waitcnt >> firstShift[bank]) & 3u];
      const unsigned sequentialCycles = (waitcnt & (1u << seqShift[bank]))
                                            ? 1u
                                            : (bank == 0u   ? 2u
                                               : bank == 1u ? 4u
                                                            : 8u);
      cost = sequential ? sequentialCycles : first;
    } else if (region == 0x0Eu) {
      cost = 5;
    }

    // Publish the current beat before advancing peripherals. Re-entrant DMA
    // accesses then update bus history before the next CPU beat is scheduled.
    lastAccessAddress_ = current;
    lastAccessRegion_ = sequenceRegion;
    lastAccessWidth_ = width == 1u ? 1u : 2u;
    hasLastAccess_ = true;
    total += cost;
    accessCycles_ += cost;
    if (cycleCallback_) cycleCallback_(cost);
    // Registers are observable state: peripherals must be up to date. Video
    // memory only matters on writes (see notifyVideoWrite).
    if (syncCallback_ && region == 0x04u) syncCallback_();
  }
  return total;
}

uint8_t GBABus::read8(uint32_t address) {
  chargeAccess(address, 1);
  const uint8_t value = readMapped8(address);
  const unsigned shift = (address & 3u) * 8u;
  openBus_ = (openBus_ & ~(0xFFu << shift)) | (uint32_t{value} << shift);
  if (address < 0x4000u && biosLoaded_ && cpu_.reg(ARM7TDMI::kPc) < 0x4000u &&
      (address & 3u) == 3u) {
    const uint32_t base = address & ~3u;
    biosLatch_ = uint32_t{readMapped8(base)} |
                 (uint32_t{readMapped8(base + 1u)} << 8u) |
                 (uint32_t{readMapped8(base + 2u)} << 16u) |
                 (uint32_t{readMapped8(base + 3u)} << 24u);
  }
  return value;
}

uint16_t GBABus::read16(uint32_t address) {
  chargeAccess(address & ~1u, 2);
  if (address >= 0x0E000000u && address < 0x10000000u)
    return static_cast<uint16_t>(readMapped8(address) * 0x0101u);
  if ((saveType_ == SaveType::kEeprom512B ||
       saveType_ == SaveType::kEeprom8K) &&
      address >= 0x0DFFFF00u && address < 0x0E000000u)
    return readEepromBit();
  const uint32_t aligned = address & ~1u;
  const uint16_t value = static_cast<uint16_t>(
      readMapped8(aligned) | (uint16_t{readMapped8(aligned + 1u)} << 8u));
  const unsigned lane = (aligned & 2u) * 8u;
  openBus_ = (openBus_ & ~(0xFFFFu << lane)) | (uint32_t{value} << lane);
  return (address & 1u) ? static_cast<uint16_t>((value >> 8u) | (value << 8u))
                        : value;
}

uint32_t GBABus::read32(uint32_t address) {
  if (address >= 0x0E000000u && address < 0x10000000u) {
    chargeAccess(address, 4);
    return uint32_t{readMapped8(address)} * 0x01010101u;
  }
  const uint32_t aligned = address & ~3u;
  // ARM7TDMI word transfers are two 16-bit bus beats. Keep the read between
  // beats so DMA and PPU events can occur before the upper halfword is read.
  const uint32_t value =
      uint32_t{read16(aligned)} | (uint32_t{read16(aligned + 2u)} << 16u);
  if (address < 0x4000u && biosLoaded_ && cpu_.reg(ARM7TDMI::kPc) < 0x4000u)
    biosLatch_ = value;
  openBus_ = value;
  return rotateRight(value, (address & 3u) * 8u);
}

void GBABus::write8(uint32_t address, uint8_t value) {
  chargeAccess(address, 1);
  writeMapped8(address, value);
  const unsigned shift = (address & 3u) * 8u;
  openBus_ = (openBus_ & ~(0xFFu << shift)) | (uint32_t{value} << shift);
}

void GBABus::write16(uint32_t address, uint16_t value) {
  chargeAccess(address & ~1u, 2);
  if (address >= 0x0E000000u && address < 0x10000000u) {
    writeMapped8(address, static_cast<uint8_t>(value >> ((address & 1u) * 8u)));
    return;
  }
  if ((saveType_ == SaveType::kEeprom512B ||
       saveType_ == SaveType::kEeprom8K) &&
      address >= 0x0DFFFF00u && address < 0x0E000000u) {
    writeEepromBit(static_cast<uint8_t>(value & 1u));
    return;
  }
  const uint32_t aligned = address & ~1u;
  const uint8_t low = static_cast<uint8_t>(value);
  const uint8_t high = static_cast<uint8_t>(value >> 8u);
  if (aligned >= 0x05000000u && aligned < 0x08000000u)
    notifyVideoWrite(aligned);
  if (aligned >= 0x05000000u && aligned < 0x06000000u) {
    const auto offset = (aligned - 0x05000000u) & 0x3FEu;
    palette_[offset] = low;
    palette_[offset + 1u] = high;
  } else if (aligned >= 0x06000000u && aligned < 0x07000000u) {
    uint32_t offset = (aligned - 0x06000000u) & 0x1FFFFu;
    if (offset >= 0x18000u) offset -= 0x8000u;
    offset &= 0x1FFFEu;
    vram_[offset] = low;
    vram_[offset + 1u] = high;
  } else if (aligned >= 0x07000000u && aligned < 0x08000000u) {
    const auto offset = (aligned - 0x07000000u) & 0x3FEu;
    oam_[offset] = low;
    oam_[offset + 1u] = high;
  } else {
    writeMapped8(aligned, low);
    writeMapped8(aligned + 1u, high);
  }
  openBus_ = (uint32_t{value} << ((address & 2u) * 8u)) |
             (openBus_ & ~(0xFFFFu << ((address & 2u) * 8u)));
}

void GBABus::write32(uint32_t address, uint32_t value) {
  if (address >= 0x0E000000u && address < 0x10000000u) {
    chargeAccess(address, 4);
    writeMapped8(address, static_cast<uint8_t>(value >> ((address & 3u) * 8u)));
    return;
  }
  const uint32_t aligned = address & ~3u;
  if (aligned == 0x040000A0u || aligned == 0x040000A4u) {
    const unsigned fifo = aligned == 0x040000A0u ? 0u : 1u;
    chargeAccess(aligned, 2u);
    for (unsigned i = 0; i < 2; ++i) {
      if (soundFifoCount_[fifo] == 32u) break;
      soundFifos_[fifo][soundFifoWrite_[fifo]] =
          static_cast<int8_t>(value >> (i * 8u));
      soundFifoWrite_[fifo] = (soundFifoWrite_[fifo] + 1u) & 31u;
      ++soundFifoCount_[fifo];
    }
    chargeAccess(aligned + 2u, 2u);
    for (unsigned i = 2; i < 4; ++i) {
      if (soundFifoCount_[fifo] == 32u) break;
      soundFifos_[fifo][soundFifoWrite_[fifo]] =
          static_cast<int8_t>(value >> (i * 8u));
      soundFifoWrite_[fifo] = (soundFifoWrite_[fifo] + 1u) & 31u;
      ++soundFifoCount_[fifo];
    }
    openBus_ = value;
    return;
  }
  write16(aligned, static_cast<uint16_t>(value));
  write16(aligned + 2u, static_cast<uint16_t>(value >> 16u));
  openBus_ = value;
}

uint8_t GBABus::readSave(uint32_t address) {
  if (save_.empty()) return 0xFF;
  const uint32_t offset = address & 0xFFFFu;
  if (saveType_ == SaveType::kEeprom512B || saveType_ == SaveType::kEeprom8K)
    return readEepromBit();
  if (saveType_ == SaveType::kFlash64K || saveType_ == SaveType::kFlash128K) {
    if (flashIdMode_) {
      if (offset == 0) return 0xC2;
      if (offset == 1) return saveType_ == SaveType::kFlash128K ? 0x09 : 0x1C;
    }
    const std::size_t bankOffset = saveType_ == SaveType::kFlash128K
                                       ? std::size_t{flashBank_} * 0x10000u
                                       : 0u;
    return save_[(bankOffset + offset) % save_.size()];
  }
  return save_[offset % save_.size()];
}

void GBABus::writeSave(uint32_t address, uint8_t value) {
  if (save_.empty()) return;
  if (saveType_ == SaveType::kEeprom512B || saveType_ == SaveType::kEeprom8K) {
    writeEepromBit(value & 1u);
    return;
  }
  if (saveType_ == SaveType::kFlash64K || saveType_ == SaveType::kFlash128K) {
    flashCommand(address & 0xFFFFu, value);
    return;
  }
  auto& byte = save_[(address & 0xFFFFu) % save_.size()];
  if (byte != value) {
    byte = value;
    saveDirty_ = true;
  }
}

void GBABus::flashCommand(uint32_t address, uint8_t value) {
  switch (flashCommandState_) {
    case 0:
      if (address == 0x5555u && value == 0xAAu) flashCommandState_ = 1;
      break;
    case 1:
      flashCommandState_ = (address == 0x2AAAu && value == 0x55u) ? 2 : 0;
      break;
    case 2:
      flashCommandState_ = 0;
      if (address != 0x5555u) break;
      if (value == 0x90u)
        flashIdMode_ = true;
      else if (value == 0xF0u)
        flashIdMode_ = false;
      else if (value == 0xA0u)
        flashCommandState_ = 3;
      else if (value == 0x80u)
        flashCommandState_ = 4;
      else if (value == 0xB0u && saveType_ == SaveType::kFlash128K)
        flashCommandState_ = 6;
      break;
    case 3: {
      const std::size_t bankOffset = std::size_t{flashBank_} * 0x10000u;
      auto& byte = save_[(bankOffset + address) % save_.size()];
      const uint8_t next = static_cast<uint8_t>(byte & value);
      if (next != byte) {
        byte = next;
        saveDirty_ = true;
      }
      flashCommandState_ = 0;
      break;
    }
    case 4:
      flashCommandState_ = (address == 0x5555u && value == 0xAAu) ? 5 : 0;
      break;
    case 5:
      flashCommandState_ = (address == 0x2AAAu && value == 0x55u) ? 7 : 0;
      break;
    case 7:
      if (value == 0x10u && address == 0x5555u) {
        std::fill(save_.begin(), save_.end(), 0xFF);
        saveDirty_ = true;
      } else if (value == 0x30u) {
        const std::size_t bankOffset = std::size_t{flashBank_} * 0x10000u;
        const std::size_t sector = (bankOffset + address) & ~std::size_t{0xFFF};
        std::fill(save_.begin() + sector,
                  save_.begin() + std::min(sector + 0x1000u, save_.size()),
                  0xFF);
        saveDirty_ = true;
      }
      flashCommandState_ = 0;
      break;
    case 6:
      flashBank_ = value & 1u;
      flashCommandState_ = 0;
      break;
    default:
      flashCommandState_ = 0;
      break;
  }
}

void GBABus::writeEepromBit(uint8_t value) {
  eepromInput_.push_back(value & 1u);
  const std::size_t addressBits = saveType_ == SaveType::kEeprom8K ? 14u : 6u;
  const std::size_t commandBits = 2u + addressBits;
  if (eepromInput_.size() < commandBits + 1u) return;
  const uint8_t command =
      static_cast<uint8_t>((eepromInput_[0] << 1u) | eepromInput_[1]);
  uint32_t block = 0;
  for (std::size_t i = 0; i < addressBits; ++i)
    block = (block << 1u) | eepromInput_[2u + i];
  if (command == 2u && eepromInput_.size() >= commandBits + 64u + 1u) {
    const std::size_t offset = (block * 8u) % save_.size();
    for (std::size_t i = 0; i < 8; ++i) {
      uint8_t byte = 0;
      for (std::size_t bit = 0; bit < 8; ++bit)
        byte = static_cast<uint8_t>((byte << 1u) |
                                    eepromInput_[commandBits + i * 8u + bit]);
      save_[offset + i] = byte;
      saveDirty_ = true;
    }
    eepromInput_.clear();
  } else if (command == 3u && eepromInput_.size() >= commandBits + 1u) {
    eepromOutput_.assign(4, 0);
    for (std::size_t i = 0; i < 8; ++i) {
      const uint8_t byte = save_[(block * 8u + i) % save_.size()];
      for (int bit = 7; bit >= 0; --bit)
        eepromOutput_.push_back(static_cast<uint8_t>((byte >> bit) & 1u));
    }
    eepromOutputBit_ = 0;
    eepromInput_.clear();
  } else if (command == 0u || command == 1u) {
    eepromInput_.clear();
  }
}

uint8_t GBABus::readEepromBit() {
  if (eepromOutputBit_ >= eepromOutput_.size()) return 1;
  return eepromOutput_[eepromOutputBit_++];
}

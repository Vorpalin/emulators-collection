#include "emulators/bus/nds_bus/NDSBus.hh"

NDSBus::NDSBus() { reset(); }

void NDSBus::reset() {
  mainRam_.fill(0);
  sharedWram_.fill(0);
  arm7Wram_.fill(0);
  io_.fill(0);
  sharedWramControl_ = 0;
}

uint8_t NDSBus::readMapped8(Cpu cpu, uint32_t address) const {
  if (address >= kMainRamBase && address < 0x03000000u)
    return mainRam_[(address - kMainRamBase) % kMainRamSize];

  if (address >= kSharedWramBase && address < 0x03800000u) {
    const uint32_t offset = address - kSharedWramBase;
    // WRAMCNT (0x04000247) selects ownership and split-bank mapping.
    // Modes 1 and 3 expose one 16 KiB half to each processor; mode 3
    // swaps the physical halves relative to mode 1.
    switch (sharedWramControl_) {
      case 0:
        if (cpu == Cpu::Arm9) return sharedWram_[offset & 0x7FFFu];
        break;
      case 1:
      case 3: {
        if (offset >= 0x4000u) break;
        const uint32_t bank = (sharedWramControl_ == 1)
                                  ? (cpu == Cpu::Arm9 ? 0u : 0x4000u)
                                  : (cpu == Cpu::Arm9 ? 0x4000u : 0u);
        return sharedWram_[bank + (offset & 0x3FFFu)];
      }
      case 2:
        if (cpu == Cpu::Arm7) return sharedWram_[offset & 0x7FFFu];
        break;
      default:
        break;
    }
    return 0xFF;
  }

  if (cpu == Cpu::Arm7 && address >= kArm7WramBase &&
      address < 0x04000000u)
    return arm7Wram_[(address - kArm7WramBase) % kArm7WramSize];

  if (address >= kIoBase && address < 0x04001000u) {
    if (address == 0x04000247u) return sharedWramControl_;
    return io_[address - kIoBase];
  }

  return 0xFF;
}

void NDSBus::writeMapped8(Cpu cpu, uint32_t address, uint8_t value) {
  if (address >= kMainRamBase && address < 0x03000000u) {
    mainRam_[(address - kMainRamBase) % kMainRamSize] = value;
    return;
  }

  if (address >= kSharedWramBase && address < 0x03800000u) {
    const uint32_t offset = address - kSharedWramBase;
    switch (sharedWramControl_) {
      case 0:
        if (cpu == Cpu::Arm9) sharedWram_[offset & 0x7FFFu] = value;
        break;
      case 1:
      case 3:
        if (offset < 0x4000u) {
          const uint32_t bank = (sharedWramControl_ == 1)
                                    ? (cpu == Cpu::Arm9 ? 0u : 0x4000u)
                                    : (cpu == Cpu::Arm9 ? 0x4000u : 0u);
          sharedWram_[bank + (offset & 0x3FFFu)] = value;
        }
        break;
      case 2:
        if (cpu == Cpu::Arm7) sharedWram_[offset & 0x7FFFu] = value;
        break;
      default:
        break;
    }
    return;
  }

  if (cpu == Cpu::Arm7 && address >= kArm7WramBase &&
      address < 0x04000000u) {
    arm7Wram_[(address - kArm7WramBase) % kArm7WramSize] = value;
    return;
  }

  if (address >= kIoBase && address < 0x04001000u) {
    if (address == 0x04000247u) {
      sharedWramControl_ = value & 0x3u;
      io_[address - kIoBase] = sharedWramControl_;
    } else {
      io_[address - kIoBase] = value;
    }
  }
}

uint8_t NDSBus::read8(Cpu cpu, uint32_t address) const {
  return readMapped8(cpu, address);
}

uint16_t NDSBus::read16(Cpu cpu, uint32_t address) const {
  const uint32_t aligned = address & ~1u;
  return static_cast<uint16_t>(readMapped8(cpu, aligned) |
                               (uint16_t{readMapped8(cpu, aligned + 1u)} << 8u));
}

uint32_t NDSBus::read32(Cpu cpu, uint32_t address) const {
  const uint32_t aligned = address & ~3u;
  return static_cast<uint32_t>(readMapped8(cpu, aligned)) |
         (uint32_t{readMapped8(cpu, aligned + 1u)} << 8u) |
         (uint32_t{readMapped8(cpu, aligned + 2u)} << 16u) |
         (uint32_t{readMapped8(cpu, aligned + 3u)} << 24u);
}

void NDSBus::write8(Cpu cpu, uint32_t address, uint8_t value) {
  writeMapped8(cpu, address, value);
}

void NDSBus::write16(Cpu cpu, uint32_t address, uint16_t value) {
  const uint32_t aligned = address & ~1u;
  writeMapped8(cpu, aligned, static_cast<uint8_t>(value));
  writeMapped8(cpu, aligned + 1u, static_cast<uint8_t>(value >> 8u));
}

void NDSBus::write32(Cpu cpu, uint32_t address, uint32_t value) {
  const uint32_t aligned = address & ~3u;
  for (unsigned byte = 0; byte < 4; ++byte)
    writeMapped8(cpu, aligned + byte,
                 static_cast<uint8_t>(value >> (byte * 8u)));
}

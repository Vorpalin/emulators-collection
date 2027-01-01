#include "emulators/bus/nds_bus/NDSBus.hh"

NDSBus::NDSBus() { reset(); }

void NDSBus::reset() {
  mainRam_.fill(0);
  sharedWram_.fill(0);
  arm7Wram_.fill(0);
  io_.fill(0);
}

uint8_t NDSBus::readMapped8(Cpu cpu, uint32_t address) const {
  if (address >= kMainRamBase && address < 0x03000000u)
    return mainRam_[(address - kMainRamBase) % kMainRamSize];

  if (address >= kSharedWramBase && address < 0x03800000u) {
    // Shared WRAM is exposed through a 32 KiB physical window. The initial
    // implementation keeps the default full-window mapping; WRAMCNT banking
    // is added with the DS memory-control registers.
    if (cpu == Cpu::Arm9 || cpu == Cpu::Arm7)
      return sharedWram_[(address - kSharedWramBase) % kSharedWramSize];
  }

  if (cpu == Cpu::Arm7 && address >= kArm7WramBase &&
      address < 0x04000000u)
    return arm7Wram_[(address - kArm7WramBase) % kArm7WramSize];

  if (address >= kIoBase && address < 0x04001000u)
    return io_[address - kIoBase];

  return 0xFF;
}

void NDSBus::writeMapped8(Cpu cpu, uint32_t address, uint8_t value) {
  if (address >= kMainRamBase && address < 0x03000000u) {
    mainRam_[(address - kMainRamBase) % kMainRamSize] = value;
    return;
  }

  if (address >= kSharedWramBase && address < 0x03800000u) {
    sharedWram_[(address - kSharedWramBase) % kSharedWramSize] = value;
    return;
  }

  if (cpu == Cpu::Arm7 && address >= kArm7WramBase &&
      address < 0x04000000u) {
    arm7Wram_[(address - kArm7WramBase) % kArm7WramSize] = value;
    return;
  }

  if (address >= kIoBase && address < 0x04001000u)
    io_[address - kIoBase] = value;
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

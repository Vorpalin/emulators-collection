#include "emulators/bus/nds_bus/NDSBus.hh"

NDSBus::NDSBus() { reset(); }

void NDSBus::reset() {
  mainRam_.fill(0);
  sharedWram_.fill(0);
  arm7Wram_.fill(0);
  io_.fill(0);
  for (auto& bank : vramBanks_) bank.fill(0);
  sharedWramControl_ = 0;
}

bool NDSBus::mapLcdcVram(uint32_t address, unsigned& bank,
                          std::size_t& offset) const {
  if (address < kLcdcVramBase ||
      address >= kLcdcVramBase + kLcdcVramWindowSize)
    return false;

  // Only MST=0 (LCDC) is mapped in this first VRAM pass. Engine BG/OBJ,
  // texture, extended-palette and ARM7 mappings are intentionally separate
  // follow-up work. When LCDC windows overlap, the lowest bank index wins.
  constexpr std::array<std::size_t, 9> sizes{
      0x20000u, 0x20000u, 0x20000u, 0x20000u,
      0x10000u, 0x04000u, 0x04000u, 0x08000u, 0x04000u};
  for (unsigned candidate = 0; candidate < sizes.size(); ++candidate) {
    const uint32_t controlAddress =
        kIoBase + 0x240u + candidate + (candidate >= 7u ? 1u : 0u);
    const uint8_t control = io_[controlAddress - kIoBase];
    if ((control & 0x80u) == 0u || (control & 0x7u) != 0u) continue;

    const unsigned offsetSelect = (control >> 3u) & 0x3u;
    std::size_t bankBase = 0u;
    if (candidate <= 3u)
      bankBase = offsetSelect * 0x20000u;
    else if (candidate == 5u || candidate == 6u)
      bankBase = offsetSelect * 0x04000u;

    const uint32_t physicalBase = kLcdcVramBase +
                                  static_cast<uint32_t>(bankBase);
    if (address >= physicalBase &&
        address < physicalBase + sizes[candidate]) {
      bank = candidate;
      offset = address - physicalBase;
      return true;
    }
  }
  return false;
}

uint8_t NDSBus::readVramBank(unsigned bank, std::size_t offset) const {
  return vramBanks_[bank][offset];
}

void NDSBus::writeVramBank(unsigned bank, std::size_t offset,
                           uint8_t value) {
  vramBanks_[bank][offset] = value;
}

uint8_t NDSBus::readMapped8(Cpu cpu, uint32_t address) const {
  if (cpu == Cpu::Arm9) {
    unsigned bank = 0u;
    std::size_t offset = 0u;
    if (mapLcdcVram(address, bank, offset))
      return readVramBank(bank, offset);
  }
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
  if (cpu == Cpu::Arm9) {
    unsigned bank = 0u;
    std::size_t offset = 0u;
    if (mapLcdcVram(address, bank, offset)) {
      writeVramBank(bank, offset, value);
      return;
    }
  }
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

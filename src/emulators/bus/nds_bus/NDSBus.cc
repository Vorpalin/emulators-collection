#include "emulators/bus/nds_bus/NDSBus.hh"

NDSBus::NDSBus() { reset(); }

void NDSBus::reset() {
  mainRam_.fill(0);
  sharedWram_.fill(0);
  arm7Wram_.fill(0);
  io_.fill(0);
  for (auto& bank : vramBanks_) bank.fill(0);
  sharedWramControl_ = 0;
  vramStatus_ = 0;
}

bool NDSBus::mapLcdcVram(uint32_t address, unsigned& bank,
                          std::size_t& offset) const {
  if (address < kLcdcVramBase ||
      address >= kLcdcVramBase + kLcdcVramWindowSize)
    return false;

  constexpr std::array<std::size_t, 9> sizes{
      0x20000u, 0x20000u, 0x20000u, 0x20000u,
      0x10000u, 0x04000u, 0x04000u, 0x08000u, 0x04000u};
  for (unsigned candidate = 0; candidate < sizes.size(); ++candidate) {
    const unsigned registerOffset =
        candidate <= 6u ? candidate : candidate + 1u;
    const uint8_t control = io_[0x240u + registerOffset];
    if ((control & 0x80u) == 0u || (control & 0x7u) != 0u) continue;
    const unsigned slot = (control >> 3u) & (candidate <= 1u ? 3u : 7u);
    const std::size_t base =
        (candidate <= 3u) ? slot * 0x20000u
        : (candidate == 5u || candidate == 6u) ? slot * 0x4000u
                                                : 0u;
    if (address >= kLcdcVramBase + base &&
        address < kLcdcVramBase + base + sizes[candidate]) {
      bank = candidate;
      offset = address - (kLcdcVramBase + base);
      return true;
    }
  }
  return false;
}

bool NDSBus::mapCpuVram(Cpu cpu, uint32_t address, unsigned& bank,
                        std::size_t& offset) const {
  constexpr std::array<std::size_t, 9> sizes{
      0x20000u, 0x20000u, 0x20000u, 0x20000u,
      0x10000u, 0x04000u, 0x04000u, 0x08000u, 0x04000u};
  for (unsigned candidate = 0; candidate < sizes.size(); ++candidate) {
    const unsigned registerOffset =
        candidate <= 6u ? candidate : candidate + 1u;
    const uint8_t control = io_[0x240u + registerOffset];
    if ((control & 0x80u) == 0u) continue;
    const unsigned mode = control & (candidate <= 1u || candidate >= 7u
                                         ? 0x3u
                                         : 0x7u);
    const unsigned slot = (control >> 3u) & (candidate <= 1u ? 0x3u : 0x7u);
    uint32_t base = 0u;
    std::size_t bankOffset = 0u;
    bool mapped = false;

    if (mode == 0u) continue;  // LCDC is handled by mapLcdcVram().
    if (cpu == Cpu::Arm7) {
      if ((candidate == 2u || candidate == 3u) && mode == 2u) {
        base = kArm7VramBase + (slot & 1u) * 0x20000u;
        mapped = true;
      }
    } else if (candidate <= 1u) {
      if (mode == 1u) {
        base = kBgVramBase + slot * 0x20000u;
        mapped = true;
      } else if (mode == 2u) {
        base = kObjVramBase + (slot & 1u) * 0x20000u;
        mapped = true;
      }
    } else if (candidate == 2u || candidate == 3u) {
      if (mode == 1u) {
        base = kBgVramBase + slot * 0x20000u;
        mapped = true;
      } else if (mode == 4u) {
        base = candidate == 2u ? kBgVramBBase : kObjVramBBase;
        mapped = true;
      }
    } else if (candidate == 4u) {
      if (mode == 1u) {
        base = kBgVramBase;
        mapped = true;
      } else if (mode == 2u) {
        base = kObjVramBase;
        mapped = true;
      }
    } else if (candidate == 5u || candidate == 6u) {
      if (mode == 1u || mode == 2u) {
        const unsigned page = (slot & 1u) + ((slot & 2u) << 1u);
        base = (mode == 1u ? kBgVramBase : kObjVramBase) +
               page * 0x4000u;
        // F/G each mirror into the corresponding second 32 KiB page.
        const uint32_t second = base + 0x8000u;
        if ((address >= base && address < base + 0x4000u) ||
            (address >= second && address < second + 0x4000u)) {
          bank = candidate;
          offset = address < second ? address - base
                                    : address - second;
          return true;
        }
      }
    } else if (candidate == 7u) {
      if (mode == 1u) {
        constexpr std::array<uint32_t, 4> pages{0u, 0x4000u, 0x10000u,
                                                0x14000u};
        for (const uint32_t page : pages) {
          if (address >= kBgVramBBase + page &&
              address < kBgVramBBase + page + 0x4000u) {
            bank = candidate;
            offset = (address - (kBgVramBBase + page)) +
                     ((page >= 0x10000u) ? 0x4000u : 0u);
            return true;
          }
        }
      }
    } else if (candidate == 8u) {
      if (mode == 1u) {
        constexpr std::array<uint32_t, 4> pages{0x8000u, 0xC000u,
                                                0x18000u, 0x1C000u};
        for (const uint32_t page : pages) {
          if (address >= kBgVramBBase + page &&
              address < kBgVramBBase + page + 0x4000u) {
            bank = candidate;
            offset = (address - (kBgVramBBase + page)) & 0x3FFFu;
            return true;
          }
        }
      } else if (mode == 2u) {
        base = kObjVramBBase;
        mapped = true;
      }
    }

    if (mapped && address >= base && address < base + sizes[candidate]) {
      bank = candidate;
      offset = bankOffset + (address - base);
      return true;
    }
  }
  return false;
}

bool NDSBus::mapTextureVram(unsigned slot, unsigned& bank,
                            std::size_t& base) const {
  for (unsigned candidate = 0; candidate <= 3u; ++candidate) {
    const uint8_t control = io_[0x240u + candidate];
    if ((control & 0x80u) == 0u || (control & 0x7u) != 3u) continue;
    if (((control >> 3u) & 0x7u) == slot) {
      bank = candidate;
      base = 0u;
      return true;
    }
  }
  return false;
}

bool NDSBus::mapTexturePalette(unsigned slot, unsigned& bank,
                               std::size_t& base) const {
  // E supplies the first four 16 KiB palette pages. F/G supply the
  // additional selectable pages; this accessor exposes one physical bank
  // at a time and leaves palette-format interpretation to the renderer.
  const uint8_t e = io_[0x244u];
  if ((e & 0x80u) != 0u && (e & 0x7u) == 3u && slot < 4u) {
    bank = 4u;
    base = slot * 0x4000u;
    return true;
  }
  for (unsigned candidate = 5u; candidate <= 6u; ++candidate) {
    const uint8_t control = io_[0x240u + candidate];
    if ((control & 0x80u) != 0u && (control & 0x7u) == 3u &&
        ((control >> 3u) & 0x3u) == slot) {
      bank = candidate;
      base = 0u;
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
    if (address == 0x04000247u) return sharedWramControl_;\n    if (address == 0x04000240u + 0x6u) return vramStatus_;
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

uint8_t NDSBus::readVramBankByte(unsigned bank, std::size_t offset) const {
  if (bank >= vramBanks_.size() || offset >= vramBanks_[bank].size())
    return 0xFFu;
  return vramBanks_[bank][offset];
}

void NDSBus::writeVramBankByte(unsigned bank, std::size_t offset,
                               uint8_t value) {
  if (bank < vramBanks_.size() && offset < vramBanks_[bank].size())
    vramBanks_[bank][offset] = value;
}

uint8_t NDSBus::readTextureVramByte(unsigned slot, std::size_t offset) const {
  unsigned bank = 0u;
  std::size_t base = 0u;
  if (!mapTextureVram(slot, bank, base) || offset >= 0x20000u)
    return 0xFFu;
  return readVramBankByte(bank, base + offset);
}

uint8_t NDSBus::readTexturePaletteByte(unsigned slot,
                                       std::size_t offset) const {
  unsigned bank = 0u;
  std::size_t base = 0u;
  if (!mapTexturePalette(slot, bank, base) || offset >= 0x4000u)
    return 0xFFu;
  return readVramBankByte(bank, base + offset);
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

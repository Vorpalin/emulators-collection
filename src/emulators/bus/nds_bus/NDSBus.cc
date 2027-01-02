#include "emulators/bus/nds_bus/NDSBus.hh"

#include <algorithm>
#include <utility>

NDSBus::NDSBus() { reset(); }

void NDSBus::setAccessObserver(AccessObserver observer) {
  accessObserver_ = std::move(observer);
}

unsigned NDSBus::accessWaitCycles(Cpu cpu, uint32_t address, unsigned width,
                                  bool write) {
  (void)write;
  const unsigned index = cpu == Cpu::Arm9 ? 0u : 1u;
  uint8_t region = 0xFFu;
  unsigned nonSequential = 1u;
  unsigned sequential = 1u;
  if (address >= kMainRamBase && address < 0x03000000u) {
    region = 0u; nonSequential = cpu == Cpu::Arm9 ? 6u : 6u; sequential = 1u;
  } else if (address >= kSharedWramBase && address < 0x03800000u) {
    region = 1u; nonSequential = 1u; sequential = 1u;
  } else if (address >= kArm7WramBase && address < 0x04000000u) {
    region = 2u; nonSequential = 1u; sequential = 1u;
  } else if (address >= kIoBase && address < 0x04002000u) {
    region = 3u; nonSequential = 1u; sequential = 1u;
  } else if (address >= 0x05000000u && address < 0x07000000u) {
    region = 4u; nonSequential = 2u; sequential = 1u;
  } else if ((cpu == Cpu::Arm7 && address < 0x4000u) ||
             (cpu == Cpu::Arm9 && address >= 0xFFFF0000u && address < 0xFFFF8000u)) {
    region = 5u; nonSequential = 1u; sequential = 1u;
  } else if (address >= 0x08000000u && address < 0x0A000000u) {
    region = 6u; nonSequential = 8u; sequential = 5u;
  }
  const bool sequentialAccess = lastAccessValid_[index] &&
      lastAccessRegion_[index] == region && lastAccessEnd_[index] == address;
  lastAccessValid_[index] = region != 0xFFu;
  lastAccessRegion_[index] = region;
  lastAccessEnd_[index] = address + width;
  return sequentialAccess ? sequential : nonSequential;
}

void NDSBus::setIoCallbacks(IoRead read, IoWrite write) {
  ioRead_ = std::move(read);
  ioWrite_ = std::move(write);
}

bool NDSBus::loadCartridgeRom(const uint8_t* data, std::size_t size) {
  // Nintendo DS Slot-1 cartridges support ROM capacities up to 4 Gbit (512 MiB).
  // The CPU-visible ROM aperture is smaller; larger images are read through CARD_DATA.
  constexpr std::size_t kMaxCartridgeRomSize = 512u * 1024u * 1024u;
  if (data == nullptr || size == 0u || size > kMaxCartridgeRomSize)
    return false;
  cartridgeRom_.assign(data, data + size);
  return true;
}

bool NDSBus::loadBios(Cpu cpu, const uint8_t* data, std::size_t size) {
  const std::size_t expectedSize =
      cpu == Cpu::Arm9 ? 32u * 1024u : 16u * 1024u;
  if (data == nullptr || size != expectedSize) return false;
  auto& bios = cpu == Cpu::Arm9 ? arm9Bios_ : arm7Bios_;
  bios.assign(data, data + size);
  return true;
}

std::size_t NDSBus::biosSize(Cpu cpu) const {
  return cpu == Cpu::Arm9 ? arm9Bios_.size() : arm7Bios_.size();
}

void NDSBus::reset() {
  mainRam_.fill(0);
  sharedWram_.fill(0);
  arm7Wram_.fill(0);
  io_.fill(0);
  io_[0x354u] = 0xFFu;
  io_[0x355u] = 0x7Fu;
  palette_.fill(0);
  oam_.fill(0);
  for (auto& bank : vramBanks_) bank.fill(0);
  keyInput_ = 0x03FFu;
  touchX_ = touchY_ = 0x0200u;
  touchPressed_ = false;
  spiData_ = 0xFFu;
  firmware_.deselect();
  touchResponseLow_ = 0u;
  touchLowPending_ = false;
  keyConditionActive_ = false;
  sharedWramControl_ = 0;
  vramStatus_ = 0;
  cardDataPosition_ = 0u;
  cardCommand_ = 0u;
  cardDataRemaining_ = 0u;
  displayFifo_.clear();
  lastAccessEnd_.fill(0u);
  lastAccessRegion_.fill(0xFFu);
  lastAccessValid_.fill(false);
}

void NDSBus::setKeyState(unsigned key, bool pressed) {
  if (key >= 10u) return;
  const uint16_t mask = static_cast<uint16_t>(1u << key);
  if (pressed)
    keyInput_ &= static_cast<uint16_t>(~mask);
  else
    keyInput_ |= mask;
  updateKeyCondition();
}

void NDSBus::setTouchState(unsigned x, unsigned y, bool pressed) {
  touchX_ = static_cast<uint16_t>(std::min(x, 4095u));
  touchY_ = static_cast<uint16_t>(std::min(y, 4095u));
  touchPressed_ = pressed;
}

void NDSBus::setKeyIrqCallback(std::function<void()> callback) {
  keyIrqCallback_ = std::move(callback);
  updateKeyCondition();
}

void NDSBus::setGameCardReadCallback(std::function<void()> callback) {
  gameCardReadCallback_ = std::move(callback);
}

void NDSBus::updateKeyCondition() {
  const uint16_t keyControl = static_cast<uint16_t>(
      io_[0x132u] | (uint16_t{io_[0x133u]} << 8u));
  const uint16_t selected = keyControl & 0x03FFu;
  const uint16_t pressed =
      static_cast<uint16_t>((~keyInput_) & 0x03FFu);
  const bool condition =
      selected != 0u &&
      ((keyControl & (1u << 14u)) != 0u
           ? (pressed & selected) == selected
           : (pressed & selected) != 0u);
  if (condition && !keyConditionActive_ &&
      (keyControl & (1u << 15u)) != 0u && keyIrqCallback_)
    keyIrqCallback_();
  keyConditionActive_ = condition;
}

bool NDSBus::mapLcdcVram(uint32_t address, unsigned& bank,
                         std::size_t& offset) const {
  if (address < kLcdcVramBase ||
      address >= kLcdcVramBase + kLcdcVramWindowSize)
    return false;

  constexpr std::array<std::size_t, 9> sizes{
      0x20000u, 0x20000u, 0x20000u, 0x20000u, 0x10000u,
      0x04000u, 0x04000u, 0x08000u, 0x04000u};
  // In LCDC mode every bank has a fixed address; VRAMCNT offset is ignored.
  constexpr std::array<std::size_t, 9> bases{
      0x00000u, 0x20000u, 0x40000u, 0x60000u, 0x80000u,
      0x90000u, 0x94000u, 0x98000u, 0xA0000u};
  for (unsigned candidate = 0; candidate < sizes.size(); ++candidate) {
    const unsigned reg = candidate <= 6u ? candidate : candidate + 1u;
    const uint8_t control = io_[0x240u + reg];
    if ((control & 0x80u) == 0u || (control & 0x7u) != 0u) continue;
    const uint32_t start = kLcdcVramBase + static_cast<uint32_t>(bases[candidate]);
    if (address >= start && address < start + sizes[candidate]) {
      bank = candidate;
      offset = address - start;
      return true;
    }
  }
  return false;
}

bool NDSBus::mapCpuVram(Cpu cpu, uint32_t address, unsigned& bank,
                        std::size_t& offset) const {
  constexpr std::array<std::size_t, 9> sizes{
      0x20000u, 0x20000u, 0x20000u, 0x20000u, 0x10000u,
      0x04000u, 0x04000u, 0x08000u, 0x04000u};
  for (unsigned candidate = 0; candidate < sizes.size(); ++candidate) {
    const unsigned reg = candidate <= 6u ? candidate : candidate + 1u;
    const uint8_t control = io_[0x240u + reg];
    if ((control & 0x80u) == 0u) continue;
    const unsigned mode = control & ((candidate <= 1u || candidate >= 7u)
                                         ? 0x3u
                                         : 0x7u);
    const unsigned slot = (control >> 3u) & (candidate <= 1u ? 0x3u : 0x7u);
    uint32_t base = 0u;
    bool mapped = false;

    if (mode == 0u) continue;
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
        const uint32_t second = base + 0x8000u;
        if ((address >= base && address < base + 0x4000u) ||
            (address >= second && address < second + 0x4000u)) {
          bank = candidate;
          offset = address < second ? address - base : address - second;
          return true;
        }
      }
    } else if (candidate == 7u && mode == 1u) {
      constexpr std::array<uint32_t, 4> pages{0u, 0x4000u, 0x10000u,
                                              0x14000u};
      for (unsigned i = 0; i < pages.size(); ++i) {
        const uint32_t page = pages[i];
        if (address >= kBgVramBBase + page &&
            address < kBgVramBBase + page + 0x4000u) {
          bank = candidate;
          offset = (i & 1u) * 0x4000u + (address - (kBgVramBBase + page));
          return true;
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
            offset = address - (kBgVramBBase + page);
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
      offset = address - base;
      return true;
    }
  }
  return false;
}

bool NDSBus::mapTextureVram(unsigned slot, unsigned& bank,
                            std::size_t& base) const {
  if (slot > 7u) return false;
  for (unsigned candidate = 0; candidate <= 3u; ++candidate) {
    const uint8_t control = io_[0x240u + candidate];
    if ((control & 0x80u) != 0u && (control & 0x7u) == 3u &&
        ((control >> 3u) & 0x7u) == slot) {
      bank = candidate;
      base = 0u;
      return true;
    }
  }
  return false;
}

bool NDSBus::mapTexturePalette(unsigned slot, unsigned& bank,
                               std::size_t& base) const {
  if (slot > 7u) return false;
  const uint8_t e = io_[0x244u];
  if ((e & 0x80u) != 0u && (e & 0x7u) == 3u && slot < 4u) {
    bank = 4u;
    base = slot * 0x4000u;
    return true;
  }
  for (unsigned candidate = 5u; candidate <= 6u; ++candidate) {
    const uint8_t control = io_[0x240u + candidate];
    const unsigned selected = ((control >> 3u) & 1u) +
                              (((control >> 4u) & 1u) << 2u);
    if ((control & 0x80u) != 0u && (control & 0x7u) == 3u &&
        selected == slot) {
      bank = candidate;
      base = 0u;
      return true;
    }
  }
  return false;
}

uint8_t NDSBus::readVramBankByte(unsigned bank, std::size_t offset) const {
  if (bank >= vramBanks_.size() || offset >= vramBanks_[bank].size())
    return 0xFFu;
  return vramBanks_[bank][offset];
}

bool NDSBus::popDisplayFifoPixel(uint16_t& pixel) {
  if (displayFifo_.empty()) return false;
  pixel = displayFifo_.front();
  displayFifo_.pop_front();
  return true;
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

uint8_t NDSBus::readPaletteByte(std::size_t offset) const {
  return offset < palette_.size() ? palette_[offset] : 0xFFu;
}

uint8_t NDSBus::readOamByte(std::size_t offset) const {
  return offset < oam_.size() ? oam_[offset] : 0xFFu;
}

uint8_t NDSBus::readExtendedPaletteByte(bool engineB, bool object,
                                        unsigned slot,
                                        std::size_t offset) const {
  unsigned bank = 0u;
  std::size_t base = 0u;
  if (engineB) {
    if (object) {
      const uint8_t control = io_[0x249u];
      if ((control & 0x83u) != 0x83u || slot != 0u ||
          offset >= 0x4000u)
        return 0xFFu;
      bank = 8u;
      base = 0u;
    } else {
      const uint8_t control = io_[0x248u];
      if ((control & 0x83u) != 0x82u || slot > 3u ||
          offset >= 0x2000u)
        return 0xFFu;
      bank = 7u;
      base = slot * 0x2000u;
    }
  } else if (object) {
    if (slot != 0u || offset >= 0x4000u) return 0xFFu;
    bool found = false;
    for (unsigned candidate = 5u; candidate <= 6u; ++candidate) {
      const uint8_t control = io_[0x240u + candidate];
      if ((control & 0x9Fu) == 0x95u) {
        bank = candidate;
        found = true;
        break;
      }
    }
    if (!found) return 0xFFu;
    base = 0u;
  } else {
    if (slot > 3u || offset >= 0x4000u) return 0xFFu;
    const uint8_t e = io_[0x244u];
    if ((e & 0x87u) == 0x84u) {
      bank = 4u;
      base = slot * 0x2000u;
    } else {
      bool found = false;
      for (unsigned candidate = 5u; candidate <= 6u; ++candidate) {
        const uint8_t control = io_[0x240u + candidate];
        const unsigned selected = ((control >> 3u) & 1u) << 1u;
        if ((control & 0x87u) == 0x84u &&
            slot >= selected && slot <= selected + 1u) {
          bank = candidate;
          base = (slot - selected) * 0x2000u;
          found = true;
          break;
        }
      }
      if (!found || offset >= 0x2000u) return 0xFFu;
    }
  }
  return readVramBankByte(bank, base + offset);
}

uint8_t NDSBus::cardDataByte(std::size_t position) const {
  switch (cardCommand_) {
    case 0x00u:  // Header, repeated every 4 KiB.
      position %= 0x1000u;
      break;
    case 0x90u:  // Chip ID before and after encryption is enabled.
    case 0xB8u:
      return static_cast<uint8_t>(kCartridgeChipId >> ((position % 4u) * 8u));
    case 0xB7u:
      break;
    default:  // 0x9F (dummy) and unsupported commands.
      return 0xFFu;
  }
  return position < cartridgeRom_.size() ? cartridgeRom_[position] : 0xFFu;
}

uint8_t NDSBus::readMapped8(Cpu cpu, uint32_t address) const {
  if (cpu == Cpu::Arm9 &&
      (address == 0x040001A6u || address == 0x040001A7u)) {
    const std::size_t index = address - kIoBase;
    return static_cast<uint8_t>((io_[index] & 0x7Fu) |
                                (cardDataRemaining_ != 0u ? 0x80u : 0u));
  }
  if (address >= 0x04100010u && address < 0x04100014u) {
    if (cardDataRemaining_ == 0u) return 0xFFu;
    const std::size_t position = cardDataPosition_++;
    --cardDataRemaining_;
    return cardDataByte(position);
  }
  if (cpu == Cpu::Arm7 && address == 0x040001C2u) return spiData_;
  if (address == 0x04000130u)
    return static_cast<uint8_t>(keyInput_);
  if (address == 0x04000131u)
    return static_cast<uint8_t>(keyInput_ >> 8u);
  // The two processors have distinct, user-supplied boot ROM images.
  if (cpu == Cpu::Arm7 && address < 0x00004000u)
    return address < arm7Bios_.size() ? arm7Bios_[address] : 0xFFu;
  if (cpu == Cpu::Arm9 && address >= 0xFFFF0000u &&
      address < 0xFFFF8000u) {
    const std::size_t offset = address - 0xFFFF0000u;
    return offset < arm9Bios_.size() ? arm9Bios_[offset] : 0xFFu;
  }
  // Slot-1 ROM is exposed through the read-only 32 MiB cartridge window.
  if (address >= 0x08000000u && address < 0x0A000000u) {
    const std::size_t offset = address - 0x08000000u;
    return offset < cartridgeRom_.size() ? cartridgeRom_[offset] : 0xFFu;
  }
  if (cpu == Cpu::Arm9 && address >= 0x05000000u &&
      address < 0x05000800u)
    return palette_[address - 0x05000000u];
  if (cpu == Cpu::Arm9 && address >= 0x07000000u &&
      address < 0x07000800u)
    return oam_[address - 0x07000000u];
  unsigned bank = 0u;
  std::size_t offset = 0u;
  if ((cpu == Cpu::Arm9 && mapLcdcVram(address, bank, offset)) ||
      mapCpuVram(cpu, address, bank, offset))
    return readVramBankByte(bank, offset);

  if (address >= kMainRamBase && address < 0x03000000u)
    return mainRam_[(address - kMainRamBase) % kMainRamSize];

  if (address >= kSharedWramBase && address < 0x03800000u) {
    const uint32_t wramOffset = address - kSharedWramBase;
    switch (sharedWramControl_) {
      case 0:
        if (cpu == Cpu::Arm9) return sharedWram_[wramOffset & 0x7FFFu];
        break;
      case 1:
        if (cpu == Cpu::Arm9 && wramOffset < 0x4000u)
          return sharedWram_[wramOffset];
        if (cpu == Cpu::Arm7 && wramOffset >= 0x4000u &&
            wramOffset < 0x8000u)
          return sharedWram_[wramOffset];
        break;
      case 3:
        if (cpu == Cpu::Arm7 && wramOffset < 0x4000u)
          return sharedWram_[wramOffset];
        if (cpu == Cpu::Arm9 && wramOffset >= 0x4000u &&
            wramOffset < 0x8000u)
          return sharedWram_[wramOffset];
        break;
      case 2:
        if (cpu == Cpu::Arm7) return sharedWram_[wramOffset & 0x7FFFu];
        break;
      default:
        break;
    }
    return 0xFFu;
  }

  if (cpu == Cpu::Arm7 && address >= kArm7WramBase &&
      address < 0x04000000u)
    return arm7Wram_[(address - kArm7WramBase) % kArm7WramSize];

  if (address >= kIoBase && address < 0x04002000u) {
    if (address == 0x04000247u) return sharedWramControl_;
    if (cpu == Cpu::Arm7 && address == 0x04000240u) return vramStatus_;
    return io_[address - kIoBase];
  }
  return 0xFFu;
}

void NDSBus::writeMapped8(Cpu cpu, uint32_t address, uint8_t value) {
  if (cpu == Cpu::Arm7 && address == 0x040001C2u) {
    const uint16_t control = static_cast<uint16_t>(
        io_[0x1C0u] | (uint16_t{io_[0x1C1u]} << 8u));
    spiData_ = 0xFFu;
    const unsigned device = (control >> 8u) & 3u;
    if ((control & 0x8000u) != 0u && device == 1u)
      spiData_ = firmware_.transfer(value, (control & 0x0800u) != 0u);
    if ((control & 0x8000u) != 0u && device == 2u) {
      if (!touchLowPending_) {
        const unsigned channel = (value >> 4u) & 7u;
        unsigned sample = 0xFFFu;
        switch (channel) {
          case 1u: sample = touchY_; break; // Y position
          case 5u: sample = touchX_; break; // X position
          case 3u: sample = touchPressed_ ? 0x0800u : 0u; break; // Z1 contact
          case 4u: sample = touchPressed_ ? 0x0400u : 0u; break; // Z2 contact
          default: break;
        }
        spiData_ = static_cast<uint8_t>((sample >> 5u) & 0x7Fu);
        touchResponseLow_ = static_cast<uint8_t>((sample & 0x1Fu) << 3u);
        touchLowPending_ = true;
      } else {
        spiData_ = touchResponseLow_;
        touchLowPending_ = false;
      }
    }
    return;
  }
  if (address == 0x04000130u || address == 0x04000131u) return;
  if (cpu == Cpu::Arm9 && address >= 0x05000000u &&
      address < 0x05000800u) {
    const std::size_t index = (address - 0x05000000u) & ~std::size_t{1};
    palette_[index] = value;
    palette_[index + 1u] = value;
    return;
  }
  if (cpu == Cpu::Arm9 && address >= 0x07000000u &&
      address < 0x07000800u)
    return;  // OAM byte writes are ignored by the hardware.
  unsigned bank = 0u;
  std::size_t offset = 0u;
  if ((cpu == Cpu::Arm9 && mapLcdcVram(address, bank, offset)) ||
      mapCpuVram(cpu, address, bank, offset)) {
    writeVramBankByte(bank, offset, value);
    return;
  }

  if (address >= kMainRamBase && address < 0x03000000u) {
    mainRam_[(address - kMainRamBase) % kMainRamSize] = value;
    return;
  }

  if (address >= kSharedWramBase && address < 0x03800000u) {
    const uint32_t wramOffset = address - kSharedWramBase;
    switch (sharedWramControl_) {
      case 0:
        if (cpu == Cpu::Arm9) sharedWram_[wramOffset & 0x7FFFu] = value;
        break;
      case 1:
        if ((cpu == Cpu::Arm9 && wramOffset < 0x4000u) ||
            (cpu == Cpu::Arm7 && wramOffset >= 0x4000u &&
             wramOffset < 0x8000u))
          sharedWram_[wramOffset] = value;
        break;
      case 3:
        if ((cpu == Cpu::Arm7 && wramOffset < 0x4000u) ||
            (cpu == Cpu::Arm9 && wramOffset >= 0x4000u &&
             wramOffset < 0x8000u))
          sharedWram_[wramOffset] = value;
        break;
      case 2:
        if (cpu == Cpu::Arm7) sharedWram_[wramOffset & 0x7FFFu] = value;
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

  if (address >= kIoBase && address < 0x04002000u) {
    if (address == 0x040001A7u && cpu == Cpu::Arm9) {
      io_[0x1A7u] = value;
      if ((value & 0x80u) != 0u) {
        const uint32_t romControl =
            static_cast<uint32_t>(io_[0x1A4u]) |
            (uint32_t{io_[0x1A5u]} << 8u) |
            (uint32_t{io_[0x1A6u]} << 16u) |
            (uint32_t{io_[0x1A7u]} << 24u);
        const unsigned lengthCode = (romControl >> 24u) & 7u;
        cardCommand_ = io_[0x1A8u];
        cardDataPosition_ = 0u;
        cardDataRemaining_ = 0u;
        if (lengthCode != 0u) {
          if (cardCommand_ == 0xB7u)
            cardDataPosition_ =
                (uint32_t{io_[0x1A9u]} << 24u) |
                (uint32_t{io_[0x1AAu]} << 16u) |
                (uint32_t{io_[0x1ABu]} << 8u) | uint32_t{io_[0x1ACu]};
          // Code 7 is a single word, the others are 0x100 << code bytes.
          cardDataRemaining_ = lengthCode == 7u
                                   ? std::size_t{4u}
                                   : std::size_t{0x100u} << lengthCode;
          // Data-ready and busy bits are synthesized from the remaining byte count.
          if (gameCardReadCallback_) gameCardReadCallback_();
        } else {
          io_[0x1A6u] &= 0x7Fu;
          io_[0x1A7u] &= 0x7Fu;
        }
      }
    } else if (address == 0x04000247u) {
      if (cpu == Cpu::Arm9) {
        sharedWramControl_ = value & 0x3u;
        io_[address - kIoBase] = sharedWramControl_;
      }
    } else if (address == 0x04000240u && cpu == Cpu::Arm7) {
      // VRAMSTAT is read-only to ARM7; ARM9 sees VRAMCNT_A at this address.
    } else if (address >= 0x04000240u && address <= 0x04000246u) {
      const unsigned index = address - 0x04000240u;
      const uint8_t mask = index <= 1u ? 0x9Bu : index <= 3u ? 0x9Fu
                                      : index == 4u ? 0x87u : 0x9Fu;
      io_[address - kIoBase] = value & mask;
      if (index == 2u || index == 3u) {
        const uint8_t bit = static_cast<uint8_t>(1u << (index - 2u));
        if ((io_[address - kIoBase] & 0x87u) == 0x82u)
          vramStatus_ |= bit;
        else
          vramStatus_ &= static_cast<uint8_t>(~bit);
      }
    } else if (address == 0x04000248u || address == 0x04000249u) {
      io_[address - kIoBase] = value & 0x83u;
    } else if (address == 0x04000132u) {
      io_[0x132u] = value & 0xFFu;
      updateKeyCondition();
    } else if (address == 0x04000133u) {
      io_[0x133u] = value & 0xC3u;
      updateKeyCondition();
    } else {
      io_[address - kIoBase] = value;
    }
  }
}

uint8_t NDSBus::read8(Cpu cpu, uint32_t address) const {
  if (accessObserver_) accessObserver_(cpu, address, 1u, false,
                                       const_cast<NDSBus*>(this)->accessWaitCycles(cpu, address, 1u, false));
  uint32_t value = 0;
  if (ioRead_ && ioRead_(cpu, address, 1u, value))
    return static_cast<uint8_t>(value);
  return readMapped8(cpu, address);
}

uint16_t NDSBus::read16(Cpu cpu, uint32_t address) const {
  const uint32_t aligned = address & ~1u;
  if (accessObserver_) accessObserver_(cpu, aligned, 2u, false,
                                       const_cast<NDSBus*>(this)->accessWaitCycles(cpu, aligned, 2u, false));
  uint32_t value = 0;
  if (ioRead_ && ioRead_(cpu, aligned, 2u, value))
    return static_cast<uint16_t>(value);
  return static_cast<uint16_t>(readMapped8(cpu, aligned) |
                               (uint16_t{readMapped8(cpu, aligned + 1u)} << 8u));
}

uint32_t NDSBus::read32(Cpu cpu, uint32_t address) const {
  const uint32_t aligned = address & ~3u;
  if (accessObserver_) accessObserver_(cpu, aligned, 4u, false,
                                       const_cast<NDSBus*>(this)->accessWaitCycles(cpu, aligned, 4u, false));
  uint32_t value = 0;
  if (ioRead_ && ioRead_(cpu, aligned, 4u, value)) return value;
  return static_cast<uint32_t>(readMapped8(cpu, aligned)) |
         (uint32_t{readMapped8(cpu, aligned + 1u)} << 8u) |
         (uint32_t{readMapped8(cpu, aligned + 2u)} << 16u) |
         (uint32_t{readMapped8(cpu, aligned + 3u)} << 24u);
}

void NDSBus::write8(Cpu cpu, uint32_t address, uint8_t value) {
  if (accessObserver_) accessObserver_(cpu, address, 1u, true, accessWaitCycles(cpu, address, 1u, true));
  if (ioWrite_ && ioWrite_(cpu, address, 1u, value)) return;
  writeMapped8(cpu, address, value);
}

void NDSBus::write16(Cpu cpu, uint32_t address, uint16_t value) {
  const uint32_t aligned = address & ~1u;
  if (accessObserver_) accessObserver_(cpu, aligned, 2u, true, accessWaitCycles(cpu, aligned, 2u, true));
  if (ioWrite_ && ioWrite_(cpu, aligned, 2u, value)) return;
  if (cpu == Cpu::Arm9 && aligned >= 0x05000000u &&
      aligned + 1u < 0x05000800u) {
    const std::size_t index = aligned - 0x05000000u;
    palette_[index] = static_cast<uint8_t>(value);
    palette_[index + 1u] = static_cast<uint8_t>(value >> 8u);
    return;
  }
  if (cpu == Cpu::Arm9 && aligned >= 0x07000000u &&
      aligned + 1u < 0x07000800u) {
    const std::size_t index = aligned - 0x07000000u;
    oam_[index] = static_cast<uint8_t>(value);
    oam_[index + 1u] = static_cast<uint8_t>(value >> 8u);
    return;
  }
  writeMapped8(cpu, aligned, static_cast<uint8_t>(value));
  writeMapped8(cpu, aligned + 1u, static_cast<uint8_t>(value >> 8u));
}

void NDSBus::write32(Cpu cpu, uint32_t address, uint32_t value) {
  const uint32_t aligned = address & ~3u;
  if (accessObserver_) accessObserver_(cpu, aligned, 4u, true, accessWaitCycles(cpu, aligned, 4u, true));
  if (cpu == Cpu::Arm9 && aligned == 0x04000068u) {
    displayFifo_.push_back(static_cast<uint16_t>(value));
    displayFifo_.push_back(static_cast<uint16_t>(value >> 16u));
    return;
  }
  if (ioWrite_ && ioWrite_(cpu, aligned, 4u, value)) return;
  if (cpu == Cpu::Arm9 && aligned >= 0x05000000u &&
      aligned + 3u < 0x05000800u) {
    write16(cpu, aligned, static_cast<uint16_t>(value));
    write16(cpu, aligned + 2u, static_cast<uint16_t>(value >> 16u));
    return;
  }
  if (cpu == Cpu::Arm9 && aligned >= 0x07000000u &&
      aligned + 3u < 0x07000800u) {
    write16(cpu, aligned, static_cast<uint16_t>(value));
    write16(cpu, aligned + 2u, static_cast<uint16_t>(value >> 16u));
    return;
  }
  for (unsigned byte = 0; byte < 4u; ++byte)
    writeMapped8(cpu, aligned + byte,
                 static_cast<uint8_t>(value >> (byte * 8u)));
}

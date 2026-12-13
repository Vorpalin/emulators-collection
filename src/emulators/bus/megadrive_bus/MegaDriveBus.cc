#include "emulators/bus/megadrive_bus/MegaDriveBus.hh"

namespace {

constexpr uint32_t kPadTimeout = 12000;  // 68000 cycles, about 1.6 ms.

}  // namespace

MegaDriveBus::MegaDriveBus(MegaDriveCartridge &cart, MegaDriveVDP &vdp,
                           SegaPSG &psg)
    : cart_(cart), vdp_(vdp), psg_(psg) {
  reset();
}

void MegaDriveBus::reset() {
  state_ = MegaDriveBusState{};
  resetEdge_ = true;
}

void MegaDriveBus::tick(uint32_t cpuCycles) {
  for (std::size_t p = 0; p < 2; ++p) {
    if (state_.padPhase[p] == 0) continue;
    state_.padIdle[p] += cpuCycles;
    if (state_.padIdle[p] > kPadTimeout) state_.padPhase[p] = 0;
  }
}

uint8_t MegaDriveBus::versionRegister() const {
  const auto region = cart_.region();
  uint8_t v = 0x20;  // No expansion unit attached.
  if (region != MegaDriveCartridge::Region::Japan) v |= 0x80;
  if (region == MegaDriveCartridge::Region::Europe) v |= 0x40;
  return v;
}

// ---------------------------------------------------------------------------
// Controllers
// ---------------------------------------------------------------------------

bool MegaDriveBus::thLevel(int port) const {
  const auto p = static_cast<std::size_t>(port);
  if ((state_.padCtrl[p] & 0x40) == 0) return true;  // Input: pulled up.
  return (state_.padData[p] & 0x40) != 0;
}

void MegaDriveBus::padChanged(int port, bool thBefore) {
  if (port > 1) return;
  const auto p = static_cast<std::size_t>(port);
  const bool thAfter = thLevel(port);
  if (thBefore == thAfter) return;
  state_.padIdle[p] = 0;
  if (thAfter)
    state_.padPhase[p] = static_cast<uint8_t>((state_.padPhase[p] + 1) & 3);
}

uint8_t MegaDriveBus::readPad(int port) const {
  const auto p = static_cast<std::size_t>(port);
  uint8_t lines = 0x7F;  // All inputs high (not pressed), TH pulled up.
  if (port <= 1) {
    const uint16_t b = pad_[p];
    const bool th = thLevel(port);
    const unsigned phase = state_.padPhase[p];
    auto low = [b](uint16_t mask) { return (b & mask) != 0 ? 0 : 1; };
    uint8_t v = 0;
    if (th) {
      if (six_[p] && phase == 3) {
        v = static_cast<uint8_t>(low(kZ) | (low(kY) << 1) | (low(kX) << 2) |
                                 (low(kMode) << 3));
      } else {
        v = static_cast<uint8_t>(low(kUp) | (low(kDown) << 1) |
                                 (low(kLeft) << 2) | (low(kRight) << 3));
      }
      v = static_cast<uint8_t>(v | (low(kB) << 4) | (low(kC) << 5) | 0x40);
    } else {
      if (six_[p] && phase == 2) {
        v = 0;
      } else if (six_[p] && phase == 3) {
        v = 0x0F;
      } else {
        v = static_cast<uint8_t>(low(kUp) | (low(kDown) << 1));
      }
      v = static_cast<uint8_t>(v | (low(kA) << 4) | (low(kStart) << 5));
    }
    lines = v;
  }
  // Pins configured as outputs return the latched data.
  const uint8_t out = state_.padCtrl[p];
  return static_cast<uint8_t>(((state_.padData[p] & out) | (lines & ~out)) &
                              0x7F);
}

uint8_t MegaDriveBus::readIO(uint32_t reg) {
  switch (reg) {
    case 0:
      return versionRegister();
    case 1:
    case 2:
    case 3:
      return readPad(static_cast<int>(reg) - 1);
    case 4:
    case 5:
    case 6:
      return state_.padCtrl[reg - 4];
    default:
      return 0xFF;
  }
}

void MegaDriveBus::writeIO(uint32_t reg, uint8_t value) {
  if (reg >= 1 && reg <= 3) {
    const int port = static_cast<int>(reg) - 1;
    const bool before = thLevel(port);
    state_.padData[static_cast<std::size_t>(port)] = value;
    padChanged(port, before);
  } else if (reg >= 4 && reg <= 6) {
    const int port = static_cast<int>(reg) - 4;
    const bool before = thLevel(port);
    state_.padCtrl[static_cast<std::size_t>(port)] = value;
    padChanged(port, before);
  }
}

// ---------------------------------------------------------------------------
// VDP window (0xC00000-0xC0001F)
// ---------------------------------------------------------------------------

uint16_t MegaDriveBus::readVdp(uint32_t offset) {
  if (offset < 4) return vdp_.readData();
  if (offset < 8) return vdp_.readControl();
  if (offset < 0x10) return vdp_.readHV();
  return 0xFFFF;
}

void MegaDriveBus::writeVdpWord(uint32_t offset, uint16_t value) {
  if (offset < 4) {
    vdp_.writeData(value);
  } else if (offset < 8) {
    vdp_.writeControl(value);
  } else if (offset >= 0x10 && offset < 0x18) {
    psg_.write(static_cast<uint8_t>(value));
  }
}

// ---------------------------------------------------------------------------
// 68000 side
// ---------------------------------------------------------------------------

uint8_t MegaDriveBus::readByte(uint32_t address) {
  const uint32_t a = address & 0xFFFFFF;
  if (a < 0x400000) return cart_.readByte(a);
  if (a >= 0xE00000) return state_.ram[a & 0xFFFF];
  if (a >= 0xA00000 && a < 0xA10000) {
    if (!state_.busRequested) return 0xFF;
    return z80Read(static_cast<uint16_t>(a & 0x7FFF));
  }
  if (a >= 0xA10000 && a < 0xA10020) {
    return (a & 1U) != 0 ? readIO((a >> 1) & 0xF) : 0x00;
  }
  if (a == 0xA11100) return state_.busRequested ? 0x00 : 0x01;
  if (a == 0xA11101 || a == 0xA11200 || a == 0xA11201) return 0x00;
  if ((a & 0xE700E0) == 0xC00000) {
    const uint16_t w = readVdp(a & 0x1F);
    return (a & 1U) != 0 ? static_cast<uint8_t>(w)
                         : static_cast<uint8_t>(w >> 8);
  }
  return 0xFF;
}

uint16_t MegaDriveBus::readWord(uint32_t address) {
  const uint32_t a = address & 0xFFFFFE;
  if (a < 0x400000) return cart_.readWord(a);
  if (a >= 0xE00000) {
    const std::size_t i = a & 0xFFFF;
    return static_cast<uint16_t>((state_.ram[i] << 8) | state_.ram[i + 1]);
  }
  if ((a & 0xE700E0) == 0xC00000) return readVdp(a & 0x1F);
  if (a == 0xA11100) return state_.busRequested ? 0x0000 : 0x0100;
  if (a >= 0xA00000 && a < 0xA10000) {
    const uint8_t b = readByte(a);
    return static_cast<uint16_t>((b << 8) | b);
  }
  return static_cast<uint16_t>((readByte(a) << 8) | readByte(a + 1));
}

void MegaDriveBus::writeZ80Control(uint32_t address, uint8_t value, bool high) {
  if ((address & 0xFFFFFE) == 0xA11100 && high) {
    state_.busRequested = (value & 1) != 0;
  } else if ((address & 0xFFFFFE) == 0xA11200 && high) {
    const bool released = (value & 1) != 0;
    if (!released && !state_.z80Reset) resetEdge_ = true;
    state_.z80Reset = !released;
  }
}

void MegaDriveBus::writeByte(uint32_t address, uint8_t value) {
  const uint32_t a = address & 0xFFFFFF;
  if (a < 0x400000) {
    cart_.writeByte(a, value);
  } else if (a >= 0xE00000) {
    state_.ram[a & 0xFFFF] = value;
  } else if (a >= 0xA00000 && a < 0xA10000) {
    if (state_.busRequested) z80Write(static_cast<uint16_t>(a & 0x7FFF), value);
  } else if (a >= 0xA10000 && a < 0xA10020) {
    if ((a & 1U) != 0) writeIO((a >> 1) & 0xF, value);
  } else if ((a & 0xFFFFFE) == 0xA11100 || (a & 0xFFFFFE) == 0xA11200) {
    writeZ80Control(a, value, (a & 1U) == 0);
  } else if (a >= 0xA130F0 && a < 0xA13100) {
    if ((a & 1U) != 0) cart_.writeMapper(a, value);
  } else if ((a & 0xE700E0) == 0xC00000) {
    const uint32_t offset = a & 0x1F;
    if (offset >= 0x10 && offset < 0x18) {
      psg_.write(value);
    } else {
      writeVdpWord(offset & ~1U, static_cast<uint16_t>((value << 8) | value));
    }
  }
}

void MegaDriveBus::writeWord(uint32_t address, uint16_t value) {
  const uint32_t a = address & 0xFFFFFE;
  if (a >= 0xE00000) {
    const std::size_t i = a & 0xFFFF;
    state_.ram[i] = static_cast<uint8_t>(value >> 8);
    state_.ram[i + 1] = static_cast<uint8_t>(value);
  } else if ((a & 0xE700E0) == 0xC00000) {
    writeVdpWord(a & 0x1F, value);
  } else if (a >= 0xA00000 && a < 0xA10000) {
    if (state_.busRequested) {
      z80Write(static_cast<uint16_t>(a & 0x7FFF),
               static_cast<uint8_t>(value >> 8));
    }
  } else if (a == 0xA11100 || a == 0xA11200) {
    writeZ80Control(a, static_cast<uint8_t>(value >> 8), true);
  } else {
    writeByte(a, static_cast<uint8_t>(value >> 8));
    writeByte(a + 1, static_cast<uint8_t>(value));
  }
}

// ---------------------------------------------------------------------------
// Z80 side
// ---------------------------------------------------------------------------

uint8_t MegaDriveBus::z80Read(uint16_t address) {
  if (address < 0x4000) return state_.zram[address & 0x1FFF];
  if (address < 0x6000) return fm_ != nullptr ? fm_->read(address & 3) : 0x00;
  if (address < 0x8000) return 0xFF;
  const uint32_t a =
      ((static_cast<uint32_t>(state_.z80Bank) << 15) | (address & 0x7FFFU)) &
      0xFFFFFF;
  if (a >= 0xA00000 && a < 0xA10000) return 0xFF;
  return readByte(a);
}

void MegaDriveBus::z80Write(uint16_t address, uint8_t value) {
  if (address < 0x4000) {
    state_.zram[address & 0x1FFF] = value;
  } else if (address < 0x6000) {
    if (fm_ != nullptr) fm_->write(address & 3, value);
  } else if (address < 0x6100) {
    state_.z80Bank =
        static_cast<uint16_t>((state_.z80Bank >> 1) | ((value & 1U) << 8));
  } else if (address >= 0x7F00 && address < 0x8000) {
    const uint32_t offset = address & 0x1F;
    if (offset >= 0x10 && offset < 0x18) psg_.write(value);
  } else if (address >= 0x8000) {
    const uint32_t a =
        ((static_cast<uint32_t>(state_.z80Bank) << 15) | (address & 0x7FFFU)) &
        0xFFFFFF;
    if (!(a >= 0xA00000 && a < 0xA10000)) writeByte(a, value);
  }
}

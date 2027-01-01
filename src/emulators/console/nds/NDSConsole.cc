#include "emulators/console/nds/NDSConsole.hh"

namespace {

constexpr std::size_t kHeaderSize = 0x200;
constexpr uint32_t kLinesPerFrame = 263;
constexpr uint32_t kVisibleLines = 192;
// 355 dots per line, 6 ARM7 cycles per dot, 2 ARM9 cycles per ARM7 cycle.
constexpr uint32_t kArm7CyclesPerLine = 355 * 6;
constexpr uint32_t kVisibleDots = 287;
constexpr uint32_t kHBlankDots = 355 - kVisibleDots;
constexpr uint32_t kArm9CyclesPerDot = 12;

constexpr uint32_t kDisplayStatus = 0x04000004;
constexpr uint32_t kLineCounter = 0x04000006;
constexpr uint32_t kVBlankIrq = 1u << 0u;
constexpr uint32_t kHBlankIrq = 1u << 1u;
constexpr uint32_t kVCountIrq = 1u << 2u;

/// One program image described by the cartridge header.
struct Image {
  uint32_t romOffset;
  uint32_t entry;
  uint32_t address;
  uint32_t size;
};

uint32_t readWord(const uint8_t* data) {
  return static_cast<uint32_t>(data[0]) | static_cast<uint32_t>(data[1]) << 8 |
         static_cast<uint32_t>(data[2]) << 16 |
         static_cast<uint32_t>(data[3]) << 24;
}

Image readImage(const uint8_t* header) {
  return {readWord(header), readWord(header + 4), readWord(header + 8),
          readWord(header + 12)};
}

bool within(uint32_t address, uint32_t size, uint32_t base, uint32_t length) {
  return address >= base && address - base <= length &&
         size <= length - (address - base);
}

bool fitsInRom(const Image& image, std::size_t romSize) {
  return image.size != 0 && image.romOffset <= romSize &&
         image.size <= romSize - image.romOffset;
}

bool inMainRam(uint32_t address, uint32_t size) {
  return within(address, size, NDSBus::kMainRamBase, NDSBus::kMainRamSize);
}

bool inArm7Wram(uint32_t address, uint32_t size) {
  return within(address, size, NDSBus::kArm7WramBase, NDSBus::kArm7WramSize);
}

}  // namespace

NDSConsole::NDSConsole() {
  arm9_.attachMemory(arm9Memory_);
  arm9_.attachCP15(cp15_);
  arm9_.attachInterruptController(interrupts_);
  arm7_.attachInterruptController(interrupts_);
  bus_.setKeyIrqCallback([this] { interrupts_.request(NDSInterruptController::Cpu::Arm7, 1u << 12u); });
  bus_.setIoCallbacks(
      [this](NDSBus::Cpu cpu, uint32_t address, unsigned width, uint32_t& value) { return readIo(cpu, address, width, value); },
      [this](NDSBus::Cpu cpu, uint32_t address, unsigned width, uint32_t value) { return writeIo(cpu, address, width, value); });
  reset();
}

bool NDSConsole::loadProgram(const uint8_t* data, std::size_t size) {
  if (data == nullptr || size < kHeaderSize) return false;
  const Image arm9 = readImage(data + 0x20);
  const Image arm7 = readImage(data + 0x30);
  if (!fitsInRom(arm9, size) || !fitsInRom(arm7, size)) return false;
  if (!inMainRam(arm9.address, arm9.size)) return false;
  if (!inMainRam(arm7.address, arm7.size) &&
      !inArm7Wram(arm7.address, arm7.size))
    return false;
  if (!bus_.loadCartridgeRom(data, size)) return false;
  rom_.assign(data, data + size);
  reset();
  return true;
}

void NDSConsole::reset() {
  bus_.reset();
  cp15_.reset();
  arm9_.reset();
  arm7_.reset();
  scheduler_.reset();
  arm9Timers_.reset();
  arm7Timers_.reset();
  interrupts_.reset();
  arm9Dma_.reset();
  arm7Dma_.reset();
  ipc_.reset();
  apu_.reset();
  video_.reset();
  audio_.clear();
  frame_.fill(0xFF000000u);
  convertFrame();
  // Direct boot powers both 2D engines, with engine A on the top screen.
  bus_.write16(NDSBus::Cpu::Arm9, 0x04000304u, 0x8003u);
  if (rom_.empty()) return;

  const Image arm9 = readImage(rom_.data() + 0x20);
  const Image arm7 = readImage(rom_.data() + 0x30);
  for (uint32_t i = 0; i < arm9.size; ++i)
    bus_.write8(NDSBus::Cpu::Arm9, arm9.address + i, rom_[arm9.romOffset + i]);
  for (uint32_t i = 0; i < arm7.size; ++i)
    bus_.write8(NDSBus::Cpu::Arm7, arm7.address + i, rom_[arm7.romOffset + i]);

  // Bit 0 of an entry point selects Thumb state, as with BX.
  if ((arm9.entry & 1u) != 0)
    arm9_.state().setCpsr(arm9_.state().cpsr() | NDSARM9State::kThumb);
  arm9_.state().setReg(15, arm9.entry & ~1u);
  arm9_.state().setReg(13, 0x03002F7Cu);
  arm7_.core().setReg(ARM7TDMI::kPc, arm7.entry);
  arm7_.core().setReg(13, 0x0380FD80u);
}

void NDSConsole::stepFrame() {
  audio_.clear();
  if (rom_.empty()) return;

  for (uint32_t line = 0; line < kLinesPerFrame; ++line) {
    const uint16_t status = bus_.read16(NDSBus::Cpu::Arm9, kDisplayStatus);
    const uint16_t arm7Status =
        bus_.read16(NDSBus::Cpu::Arm7, kDisplayStatus);
    const bool vblank = line >= kVisibleLines && line < kLinesPerFrame - 1;
    const bool enteringVBlank = line == kVisibleLines;
    const uint16_t activeStatus =
        static_cast<uint16_t>((status & ~3u) | (vblank ? 1u : 0u));
    bus_.write16(NDSBus::Cpu::Arm9, kDisplayStatus, activeStatus);
    bus_.write16(NDSBus::Cpu::Arm9, kLineCounter,
                 static_cast<uint16_t>(line));

    if (enteringVBlank) {
      if ((status & (1u << 3u)) != 0u)
        interrupts_.request(NDSInterruptController::Cpu::Arm9, kVBlankIrq);
      if ((arm7Status & (1u << 3u)) != 0u)
        interrupts_.request(NDSInterruptController::Cpu::Arm7, kVBlankIrq);
      triggerDma(1u);
    }

    const uint16_t arm9Compare =
        static_cast<uint16_t>((status >> 8u) & 0xFFu);
    const uint16_t arm7Compare =
        static_cast<uint16_t>((arm7Status >> 8u) & 0xFFu);
    if (line == arm9Compare && (status & (1u << 5u)) != 0u)
      interrupts_.request(NDSInterruptController::Cpu::Arm9, kVCountIrq);
    if (line == arm7Compare && (arm7Status & (1u << 5u)) != 0u)
      interrupts_.request(NDSInterruptController::Cpu::Arm7, kVCountIrq);

    if (line == kVisibleLines) video_.renderFrame(bus_, frame_);

    scheduler_.runFor(
        kVisibleDots * kArm9CyclesPerDot, [this] { return arm9_.step(); },
        [this] { return arm7_.step(); });

    bus_.write16(NDSBus::Cpu::Arm9, kDisplayStatus,
                 static_cast<uint16_t>(activeStatus | (1u << 1u)));
    if ((status & (1u << 4u)) != 0u)
      interrupts_.request(NDSInterruptController::Cpu::Arm9, kHBlankIrq);
    if ((arm7Status & (1u << 4u)) != 0u)
      interrupts_.request(NDSInterruptController::Cpu::Arm7, kHBlankIrq);
    triggerDma(2u);

    scheduler_.runFor(
        kHBlankDots * kArm9CyclesPerDot, [this] { return arm9_.step(); },
        [this] { return arm7_.step(); });
    apu_.process(bus_, kArm7CyclesPerLine, sampleRate_, audio_);
  }

  convertFrame();
}

bool NDSConsole::readIo(NDSBus::Cpu busCpu, uint32_t address, unsigned width,
                        uint32_t& value) {
  const auto cpu = busCpu == NDSBus::Cpu::Arm9
                       ? NDSInterruptController::Cpu::Arm9
                       : NDSInterruptController::Cpu::Arm7;
  if (address == NDSInterruptController::kImeAddress && width == 4u) {
    value = interrupts_.ime(cpu);
    return true;
  }
  if (address >= NDSInterruptController::kIeAddress &&
      address < NDSInterruptController::kIeAddress + 8u && width == 4u) {
    value = interrupts_.readRegister(cpu, address);
    return true;
  }
  if (address >= NDSTimer::kTimerBase &&
      address < NDSTimer::kTimerBase + 0x10u && width == 2u) {
    value = (cpu == NDSInterruptController::Cpu::Arm9 ? arm9Timers_
                                                       : arm7Timers_)
                .readRegister(address);
    return true;
  }
  if (address >= NDSDMA::kDmaBase &&
      address < NDSDMA::kDmaBase + 0x30u &&
      (width == 2u || width == 4u)) {
    const auto& dma =
        cpu == NDSInterruptController::Cpu::Arm9 ? arm9Dma_ : arm7Dma_;
    if (width == 4u && (address - NDSDMA::kDmaBase) % 12u == 8u) {
      value = (dma.readRegister(address) & 0xFFFFu) |
              ((dma.readRegister(address + 2u) & 0xFFFFu) << 16u);
    } else {
      value = dma.readRegister(address);
    }
    return true;
  }
  if (address == NDSIPC::kSyncAddress && width == 2u) {
    value = ipc_.readSync(cpu);
    return true;
  }
  if (address == NDSIPC::kFifoControlAddress && width == 2u) {
    value = ipc_.readFifoControl(cpu);
    return true;
  }
  if (address == NDSIPC::kFifoReceiveAddress && width == 4u) {
    value = ipc_.receive(cpu);
    return true;
  }
  return false;
}

bool NDSConsole::writeIo(NDSBus::Cpu busCpu, uint32_t address, unsigned width,
                         uint32_t value) {
  const auto cpu = busCpu == NDSBus::Cpu::Arm9
                       ? NDSInterruptController::Cpu::Arm9
                       : NDSInterruptController::Cpu::Arm7;
  if ((address == NDSInterruptController::kImeAddress ||
       address == NDSInterruptController::kIeAddress ||
       address == NDSInterruptController::kIfAddress) &&
      width == 4u) {
    interrupts_.writeRegister(cpu, address, value);
    return true;
  }
  if (address >= NDSTimer::kTimerBase &&
      address < NDSTimer::kTimerBase + 0x10u && width == 2u) {
    (cpu == NDSInterruptController::Cpu::Arm9 ? arm9Timers_ : arm7Timers_)
        .writeRegister(address, static_cast<uint16_t>(value));
    return true;
  }
  if (address >= NDSDMA::kDmaBase &&
      address < NDSDMA::kDmaBase + 0x30u &&
      (width == 2u || width == 4u)) {
    auto& dma = cpu == NDSInterruptController::Cpu::Arm9 ? arm9Dma_ : arm7Dma_;
    uint32_t controlValue = value;
    uint32_t controlAddress = address;
    if (width == 4u && (address - NDSDMA::kDmaBase) % 12u == 8u) {
      dma.writeRegister(address, value & 0xFFFFu);
      controlAddress = address + 2u;
      controlValue = value >> 16u;
      dma.writeRegister(controlAddress, controlValue);
    } else {
      dma.writeRegister(address, value);
    }
    if ((controlAddress - NDSDMA::kDmaBase) % 12u == 10u &&
        ((controlValue >> 15u) & 1u) != 0u)
      triggerDma(0u);
    return true;
  }
  if (address == NDSIPC::kSyncAddress && width == 2u) {
    ipc_.writeSync(cpu, static_cast<uint16_t>(value));
    return true;
  }
  if (address == NDSIPC::kFifoControlAddress && width == 2u) {
    ipc_.writeFifoControl(cpu, static_cast<uint16_t>(value));
    return true;
  }
  if (address == NDSIPC::kFifoSendAddress && width == 4u) {
    ipc_.send(cpu, value);
    return true;
  }
  return false;
}

void NDSConsole::triggerDma(uint8_t timing) {
  const auto read9 = [this](uint32_t address, bool word) {
    return word ? bus_.read32(NDSBus::Cpu::Arm9, address)
                : bus_.read16(NDSBus::Cpu::Arm9, address);
  };
  const auto write9 = [this](uint32_t address, uint32_t value, bool word) {
    if (word)
      bus_.write32(NDSBus::Cpu::Arm9, address, value);
    else
      bus_.write16(NDSBus::Cpu::Arm9, address, static_cast<uint16_t>(value));
  };
  arm9Dma_.trigger(timing, read9, write9);

  const auto read7 = [this](uint32_t address, bool word) {
    return word ? bus_.read32(NDSBus::Cpu::Arm7, address)
                : bus_.read16(NDSBus::Cpu::Arm7, address);
  };
  const auto write7 = [this](uint32_t address, uint32_t value, bool word) {
    if (word)
      bus_.write32(NDSBus::Cpu::Arm7, address, value);
    else
      bus_.write16(NDSBus::Cpu::Arm7, address, static_cast<uint16_t>(value));
  };
  arm7Dma_.trigger(timing, read7, write7);
}

void NDSConsole::setKey(int key, bool pressed) {
  if (key >= 0) bus_.setKeyState(static_cast<unsigned>(key), pressed);
}

DisplayInfo NDSConsole::displayInfo(std::size_t displayId) const {
  if (displayId > 1) return {};
  return {displayId,
          NDSVideo::kWidth,
          NDSVideo::kScreenHeight,
          NDSVideo::kWidth * 4,
          displayId == 0 ? DisplayRole::Primary : DisplayRole::Secondary,
          displayId == 1};
}

const uint8_t* NDSConsole::displayFramebuffer(std::size_t displayId) const {
  if (displayId > 1) return nullptr;
  return rgba_.data() +
         displayId * NDSVideo::kWidth * NDSVideo::kScreenHeight * 4;
}

void NDSConsole::setAudioSampleRate(int hz) {
  if (hz >= 8000 && hz <= 192000) sampleRate_ = hz;
}

void NDSConsole::convertFrame() {
  for (std::size_t i = 0; i < frame_.size(); ++i) {
    const uint32_t argb = frame_[i];
    rgba_[i * 4] = static_cast<uint8_t>(argb >> 16);
    rgba_[i * 4 + 1] = static_cast<uint8_t>(argb >> 8);
    rgba_[i * 4 + 2] = static_cast<uint8_t>(argb);
    rgba_[i * 4 + 3] = static_cast<uint8_t>(argb >> 24);
  }
}

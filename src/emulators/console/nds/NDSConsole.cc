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
  video_.threeD().attach(&bus_);
  attachBiosHandlers();
  arm9_.attachMemory(arm9Memory_);
  arm9_.attachCP15(cp15_);
  arm9_.attachInterruptController(interrupts_);
  arm7_.attachInterruptController(interrupts_);
  bus_.setKeyIrqCallback([this] { interrupts_.request(NDSInterruptController::Cpu::Arm7, 1u << 12u); });
  bus_.setGameCardReadCallback([this] { requestDmaEvent(DmaEvent::GameCard); });
  scheduler_.setPeripheralTick([this](NDSScheduler::Cpu cpu, unsigned cycles) {
    if (cpu == NDSScheduler::Cpu::Arm9) {
      arm9Dma_.service(cycles);
      video_.threeD().advanceCycles(cycles);
    } else {
      arm7Dma_.service(cycles);
    }
  });
  bus_.setAccessObserver([this](NDSBus::Cpu cpu, uint32_t, unsigned, bool, unsigned wait) {
    busWaitCycles_[cpu == NDSBus::Cpu::Arm9 ? 0u : 1u] += wait;
  });
  bus_.setIoCallbacks(
      [this](NDSBus::Cpu cpu, uint32_t address, unsigned width, uint32_t& value) { return readIo(cpu, address, width, value); },
      [this](NDSBus::Cpu cpu, uint32_t address, unsigned width, uint32_t value) { return writeIo(cpu, address, width, value); });
  reset();
}

bool NDSConsole::loadBios(NDSBus::Cpu cpu, const uint8_t* data,
                          std::size_t size) {
  return bus_.loadBios(cpu, data, size);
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
  backup_.erase();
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
  displayStatus_.fill(0);
  displayVCount_.fill(0);
  arm9Dma_.reset();
  arm7Dma_.reset();
  ipc_.reset();
  apu_.reset();
  math_.reset();
  backup_.reset();
  rtc_.reset();
  video_.reset();
  audio_.clear();
  frame_.fill(0xFF000000u);
  convertFrame();
  // Direct boot powers both 2D engines, with engine A on the top screen.
  bus_.write16(NDSBus::Cpu::Arm9, 0x04000304u, 0x8003u);
  hle9_ = {};
  hle7_ = {};
  hleActive_ = false;
  if (rom_.empty()) return;
  arm9_.setExceptionBase(0xFFFF0000u);

  // When both user-supplied BIOS images are present, enter their hardware
  // reset vectors and let the BIOS perform the boot sequence. Without both
  // images, retain the development direct-boot path used by homebrew tests.
  if (bus_.biosSize(NDSBus::Cpu::Arm9) == 32u * 1024u &&
      bus_.biosSize(NDSBus::Cpu::Arm7) == 16u * 1024u &&
      !NDSHleBios::installed(bus_)) {
    arm9_.state().setReg(15, 0xFFFF0000u);
    arm7_.core().setReg(ARM7TDMI::kPc, 0x00000000u);
    return;
  }

  NDSHleBios::install(bus_);
  hleActive_ = NDSHleBios::installed(bus_);
  directBootMemory();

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

void NDSConsole::setPointer(std::size_t displayId, int x, int y,
                              bool pressed) {
  // The lower screen is the DS touch panel. Ignore pointer events aimed at
  // the upper display and release contact when the host releases the pointer.
  if (displayId != 1u) return;
  if (!pressed) {
    bus_.setTouchState(0x0200u, 0x0200u, false);
    return;
  }
  if (x < 0 || x >= 256 || y < 0 || y >= 192) {
    bus_.setTouchState(0x0200u, 0x0200u, false);
    return;
  }
  bus_.setTouchState(static_cast<unsigned>(x) << 4u,
                     static_cast<unsigned>(y) << 4u, true);
}

void NDSConsole::directBootMemory() {
  // State the firmware leaves behind: header copy and cartridge chip IDs.
  for (uint32_t i = 0; i < 0x170u && i < rom_.size(); ++i)
    bus_.write8(NDSBus::Cpu::Arm9, 0x027FFE00u + i, rom_[i]);
  for (const uint32_t address : {0x027FF800u, 0x027FF804u, 0x027FFC00u,
                                 0x027FFC04u})
    bus_.write32(NDSBus::Cpu::Arm9, address, NDSBus::kCartridgeChipId);
  bus_.write16(NDSBus::Cpu::Arm9, 0x027FFC40u, 1u);  // booted from slot 1
  const NDSFirmware firmware;
  for (uint32_t i = 0; i < 0x70u; ++i)
    bus_.write8(NDSBus::Cpu::Arm9, 0x027FFC80u + i,
                firmware.image()[NDSFirmware::kUserSettings + i]);
}

void NDSConsole::attachBiosHandlers() {
  arm9_.setSoftwareInterruptHandler([this](uint32_t number) {
    if (!hleActive_) return false;
    auto& state = arm9_.state();
    NDSHleBios::Cpu cpu;
    cpu.reg = [&state](unsigned i) { return state.reg(i); };
    cpu.setReg = [&state](unsigned i, uint32_t v) { state.setReg(i, v); };
    cpu.read8 = [this](uint32_t a) { return arm9Memory_.read8(a); };
    cpu.read16 = [this](uint32_t a) { return arm9Memory_.read16(a); };
    cpu.read32 = [this](uint32_t a) { return arm9Memory_.read32(a); };
    cpu.write8 = [this](uint32_t a, uint8_t v) { arm9Memory_.write8(a, v); };
    cpu.write16 = [this](uint32_t a, uint16_t v) { arm9Memory_.write16(a, v); };
    cpu.write32 = [this](uint32_t a, uint32_t v) { arm9Memory_.write32(a, v); };
    cpu.interruptFlagsAddress = [this] {
      return (cp15_.dtcmRegion() & 0xFFFFF000u) + 0x3FF8u;
    };
    cpu.enableInterrupts = [this] {
      bus_.write32(NDSBus::Cpu::Arm9, NDSInterruptController::kImeAddress, 1u);
    };
    cpu.repeatCall = [&state] {
      const bool thumb = (state.cpsr() & NDSARM9State::kThumb) != 0u;
      state.setReg(15, state.reg(15) - (thumb ? 2u : 4u));
    };
    NDSHleBios::call(number, cpu, hle9_);
    return true;
  });
  arm7_.core().setSoftwareInterruptHandler([this](uint32_t number) {
    if (!hleActive_) return false;
    auto& core = arm7_.core();
    constexpr auto kArm7 = NDSBus::Cpu::Arm7;
    NDSHleBios::Cpu cpu;
    cpu.reg = [&core](unsigned i) { return core.reg(i); };
    cpu.setReg = [&core](unsigned i, uint32_t v) { core.setReg(i, v); };
    cpu.read8 = [this](uint32_t a) { return bus_.read8(kArm7, a); };
    cpu.read16 = [this](uint32_t a) { return bus_.read16(kArm7, a); };
    cpu.read32 = [this](uint32_t a) { return bus_.read32(kArm7, a); };
    cpu.write8 = [this](uint32_t a, uint8_t v) { bus_.write8(kArm7, a, v); };
    cpu.write16 = [this](uint32_t a, uint16_t v) { bus_.write16(kArm7, a, v); };
    cpu.write32 = [this](uint32_t a, uint32_t v) { bus_.write32(kArm7, a, v); };
    cpu.interruptFlagsAddress = [] { return 0x0380FFF8u; };
    cpu.enableInterrupts = [this] {
      bus_.write32(kArm7, NDSInterruptController::kImeAddress, 1u);
    };
    cpu.repeatCall = [&core] {
      const bool thumb = (core.cpsr() & 0x20u) != 0u;
      core.setReg(ARM7TDMI::kPc,
                  core.reg(ARM7TDMI::kPc) - (thumb ? 2u : 4u));
    };
    NDSHleBios::call(number, cpu, hle7_);
    return true;
  });
}

unsigned NDSConsole::stepCpu(NDSBus::Cpu cpu) {
  const bool arm9 = cpu == NDSBus::Cpu::Arm9;
  const unsigned busIndex = arm9 ? 0u : 1u;
  // DMA may have occupied this CPU's bus between instruction steps.
  // Consume those pending stalls together with accesses made by this step.
  const unsigned pendingWait = busWaitCycles_[busIndex];
  busWaitCycles_[busIndex] = 0u;
  auto& state = arm9 ? hle9_ : hle7_;
  if (state.halted) {
    const auto irqCpu = arm9 ? NDSInterruptController::Cpu::Arm9
                             : NDSInterruptController::Cpu::Arm7;
    const uint32_t pending =
        interrupts_.readRegister(irqCpu,
                                 NDSInterruptController::kIeAddress) &
        interrupts_.readRegister(irqCpu, NDSInterruptController::kIfAddress);
    if (pending == 0u) return 1u + pendingWait;
    state.halted = false;
  }
  const unsigned cycles = arm9 ? arm9_.step() : arm7_.step();
  const unsigned busCycles = busWaitCycles_[busIndex];
  busWaitCycles_[busIndex] = 0u;
  return cycles + pendingWait + busCycles;
}

NDSConsole::CpuReport NDSConsole::report(NDSBus::Cpu cpu) {
  const bool arm9 = cpu == NDSBus::Cpu::Arm9;
  const auto& state = arm9 ? hle9_ : hle7_;
  CpuReport out;
  out.pc = arm9 ? arm9_.state().reg(15) : arm7_.core().reg(ARM7TDMI::kPc);
  out.halted = state.halted;
  out.undefinedCount = arm9 ? arm9_.undefinedCount() : 0u;
  out.firstUndefinedPc = arm9 ? arm9_.firstUndefinedPc() : 0u;
  out.biosCalls = state.calls;
  return out;
}

void NDSConsole::stepFrame() {
  audio_.clear();
  if (rom_.empty()) return;

  for (uint32_t line = 0; line < kLinesPerFrame; ++line) {
    const uint16_t status = displayStatus_[0];
    const uint16_t arm7Status = displayStatus_[1];
    const bool vblank = line >= kVisibleLines && line < kLinesPerFrame - 1;
    const bool enteringVBlank = line == kVisibleLines;
    const uint16_t arm9Compare =
        static_cast<uint16_t>((status >> 8u) & 0xFFu);
    const uint16_t arm7Compare =
        static_cast<uint16_t>((arm7Status >> 8u) & 0xFFu);
    const bool arm9VCountMatch = line == arm9Compare;
    const bool arm7VCountMatch = line == arm7Compare;
    const uint16_t activeStatus = static_cast<uint16_t>(
        (status & ~7u) | (vblank ? 1u : 0u) |
        (arm9VCountMatch ? (1u << 2u) : 0u));
    const uint16_t arm7ActiveStatus = static_cast<uint16_t>(
        (arm7Status & ~7u) | (vblank ? 1u : 0u) |
        (arm7VCountMatch ? (1u << 2u) : 0u));
    displayStatus_[0] = activeStatus;
    displayStatus_[1] = arm7ActiveStatus;
    displayVCount_[0] = static_cast<uint16_t>(line);
    displayVCount_[1] = static_cast<uint16_t>(line);

    if (enteringVBlank) {
      if ((status & (1u << 3u)) != 0u)
        interrupts_.request(NDSInterruptController::Cpu::Arm9, kVBlankIrq);
      if ((arm7Status & (1u << 3u)) != 0u)
        interrupts_.request(NDSInterruptController::Cpu::Arm7, kVBlankIrq);
      requestDmaEvent(DmaEvent::VBlank);
    }

    if (arm9VCountMatch && (status & (1u << 5u)) != 0u)
      interrupts_.request(NDSInterruptController::Cpu::Arm9, kVCountIrq);
    if (arm7VCountMatch && (arm7Status & (1u << 5u)) != 0u)
      interrupts_.request(NDSInterruptController::Cpu::Arm7, kVCountIrq);

    if (line == kVisibleLines) {
      video_.threeD().onVBlank();
      video_.renderFrame(bus_, frame_);
    }

    scheduler_.runFor(
        kVisibleDots * kArm9CyclesPerDot, [this] { return stepCpu(NDSBus::Cpu::Arm9); },
        [this] { return stepCpu(NDSBus::Cpu::Arm7); });

    displayStatus_[0] = static_cast<uint16_t>(activeStatus | (1u << 1u));
    displayStatus_[1] = static_cast<uint16_t>(arm7ActiveStatus | (1u << 1u));
    if ((status & (1u << 4u)) != 0u)
      interrupts_.request(NDSInterruptController::Cpu::Arm9, kHBlankIrq);
    if ((arm7Status & (1u << 4u)) != 0u)
      interrupts_.request(NDSInterruptController::Cpu::Arm7, kHBlankIrq);
    requestDmaEvent(DmaEvent::HBlank);

    scheduler_.runFor(
        kHBlankDots * kArm9CyclesPerDot, [this] { return stepCpu(NDSBus::Cpu::Arm9); },
        [this] { return stepCpu(NDSBus::Cpu::Arm7); });
    apu_.process(bus_, kArm7CyclesPerLine, sampleRate_, audio_);
  }

  convertFrame();
}

bool NDSConsole::readIo(NDSBus::Cpu busCpu, uint32_t address, unsigned width,
                        uint32_t& value) {
  const auto cpu = busCpu == NDSBus::Cpu::Arm9
                       ? NDSInterruptController::Cpu::Arm9
                       : NDSInterruptController::Cpu::Arm7;
  const auto lane = [address](uint32_t aligned) {
    return static_cast<unsigned>((address - aligned) * 8u);
  };
  const auto extract = [&](uint32_t raw, uint32_t aligned) {
    const unsigned shift = lane(aligned);
    const uint32_t mask = width == 1u ? 0xFFu
                         : width == 2u ? 0xFFFFu
                                       : 0xFFFFFFFFu;
    return (raw >> shift) & mask;
  };

  // The real-time clock is wired to the ARM7 only.
  if (busCpu == NDSBus::Cpu::Arm7 && address == NDSRTC::kAddress) {
    value = rtc_.read();
    return true;
  }

  if (busCpu == NDSBus::Cpu::Arm9 && address >= NDSMath::kBase &&
      address < NDSMath::kBase + NDSMath::kSize) {
    value = 0;
    for (unsigned i = 0; i < width; ++i)
      value |= uint32_t{math_.read8(address + i)} << (i * 8u);
    return true;
  }

  if (address >= NDSBackup::kControlAddress &&
      address <= NDSBackup::kDataAddress + 1u) {
    value = 0;
    for (unsigned i = 0; i < width; ++i)
      value |= uint32_t{backup_.read8(address + i)} << (i * 8u);
    return true;
  }

  if (busCpu == NDSBus::Cpu::Arm9 && address >= 0x04000600u &&
      address < 0x040006A4u) {
    const uint32_t word = video_.threeD().readRegister(address & ~3u);
    value = word >> ((address & 3u) * 8u);
    if (width < 4u) value &= (1u << (width * 8u)) - 1u;
    return true;
  }

  if (address >= kDisplayStatus && address < kDisplayStatus + 4u) {
    const std::size_t index = cpu == NDSInterruptController::Cpu::Arm9 ? 0u : 1u;
    const uint32_t raw = static_cast<uint32_t>(displayStatus_[index]) |
                         (static_cast<uint32_t>(displayVCount_[index]) << 16u);
    const uint32_t aligned = address & ~3u;
    const unsigned shift = static_cast<unsigned>((address - aligned) * 8u);
    const uint32_t mask = width == 1u ? 0xFFu
                         : width == 2u ? 0xFFFFu
                                       : 0xFFFFFFFFu;
    value = (raw >> shift) & mask;
    return true;
  }

  if (address >= NDSInterruptController::kImeAddress &&
      address < NDSInterruptController::kIfAddress + 4u) {
    const uint32_t reg = address & ~3u;
    if (reg == NDSInterruptController::kImeAddress ||
        reg == NDSInterruptController::kIeAddress ||
        reg == NDSInterruptController::kIfAddress) {
      value = extract(interrupts_.readRegister(cpu, reg), reg);
      return true;
    }
  }

  if (address >= NDSTimer::kTimerBase &&
      address < NDSTimer::kTimerBase + 0x10u) {
    const uint32_t reg = address & ~3u;
    const auto& timers = cpu == NDSInterruptController::Cpu::Arm9
                             ? arm9Timers_ : arm7Timers_;
    uint32_t raw = timers.readRegister(reg) |
                   (static_cast<uint32_t>(timers.readRegister(reg + 2u)) << 16u);
    const unsigned shift = static_cast<unsigned>((address - reg) * 8u);
    const uint32_t mask = width == 1u ? 0xFFu : width == 2u ? 0xFFFFu : 0xFFFFFFFFu;
    value = (raw >> shift) & mask;
    return true;
  }

  if (address >= NDSDMA::kDmaBase &&
      address < NDSDMA::kDmaBase + 0x30u) {
    const auto& dma =
        cpu == NDSInterruptController::Cpu::Arm9 ? arm9Dma_ : arm7Dma_;
    const uint32_t offset = address - NDSDMA::kDmaBase;
    const uint32_t channelBase = NDSDMA::kDmaBase + (offset / 12u) * 12u;
    const uint32_t within = offset % 12u;
    const uint32_t reg = within < 4u ? channelBase
                        : within < 8u ? channelBase + 4u
                        : within < 10u ? channelBase + 8u
                                       : channelBase + 10u;
    uint32_t raw = dma.readRegister(reg);
    if (width == 4u && within == 8u)
      raw |= (dma.readRegister(reg + 2u) & 0xFFFFu) << 16u;
    value = extract(raw, reg);
    return true;
  }

  if (address >= NDSIPC::kSyncAddress &&
      address < NDSIPC::kFifoControlAddress + 2u) {
    const uint32_t reg = address & ~1u;
    const uint32_t raw = reg == NDSIPC::kSyncAddress
                             ? ipc_.readSync(cpu)
                             : ipc_.readFifoControl(cpu);
    value = extract(raw, reg);
    return true;
  }
  if (address >= NDSIPC::kFifoReceiveAddress &&
      address < NDSIPC::kFifoReceiveAddress + 4u) {
    value = extract(ipc_.receive(cpu), NDSIPC::kFifoReceiveAddress);
    return true;
  }
  return false;
}

bool NDSConsole::writeIo(NDSBus::Cpu busCpu, uint32_t address, unsigned width,
                         uint32_t value) {
  const auto cpu = busCpu == NDSBus::Cpu::Arm9
                       ? NDSInterruptController::Cpu::Arm9
                       : NDSInterruptController::Cpu::Arm7;
  const uint32_t byteMask = width == 1u ? 0xFFu
                            : width == 2u ? 0xFFFFu
                                          : 0xFFFFFFFFu;
  const auto merge = [&](uint32_t oldValue, uint32_t aligned) {
    const unsigned shift = static_cast<unsigned>((address - aligned) * 8u);
    const uint32_t mask = byteMask << shift;
    return (oldValue & ~mask) | ((value << shift) & mask);
  };

  if (busCpu == NDSBus::Cpu::Arm7 && address == NDSRTC::kAddress) {
    rtc_.write(static_cast<uint8_t>(value));
    return true;
  }

  if (busCpu == NDSBus::Cpu::Arm9 && address >= NDSMath::kBase &&
      address < NDSMath::kBase + NDSMath::kSize) {
    for (unsigned i = 0; i < width; ++i)
      math_.write8(address + i, static_cast<uint8_t>(value >> (i * 8u)));
    return true;
  }

  if (busCpu == NDSBus::Cpu::Arm9 && width == 4u &&
      video_.threeD().writePort(address, value)) {
    requestGeometryIrq();
    return true;
  }
  if (busCpu == NDSBus::Cpu::Arm9 && address >= 0x04000600u &&
      address < 0x04000604u) {
    const unsigned shift = (address & 3u) * 8u;
    const uint32_t bytes = width >= 4u ? 0xFFFFFFFFu : (1u << (width * 8u)) - 1u;
    video_.threeD().writeStatus(value << shift, bytes << shift);
    requestGeometryIrq();
    return true;
  }

  // Ascending byte order applies the control bits before the data byte.
  if (address >= NDSBackup::kControlAddress &&
      address <= NDSBackup::kDataAddress + 1u) {
    for (unsigned i = 0; i < width; ++i)
      backup_.write8(address + i, static_cast<uint8_t>(value >> (i * 8u)));
    return true;
  }

  if (address >= kDisplayStatus && address < kDisplayStatus + 4u) {
    const std::size_t index = cpu == NDSInterruptController::Cpu::Arm9 ? 0u : 1u;
    const uint32_t reg = address & ~1u;
    if (reg == kDisplayStatus) {
      const unsigned shift = static_cast<unsigned>((address - reg) * 8u);
      const uint32_t accessMask = width == 1u ? 0xFFu
                                  : width == 2u ? 0xFFFFu
                                                : 0xFFFFFFFFu;
      const uint32_t mask = accessMask << shift;
      const uint32_t merged = (displayStatus_[index] & ~mask) | ((value << shift) & mask);
      displayStatus_[index] = static_cast<uint16_t>(
          (displayStatus_[index] & ~0xFF38u) | (merged & 0xFF38u));
    }
    // VCOUNT is read-only.
    return true;
  }

  if (address >= NDSInterruptController::kImeAddress &&
      address < NDSInterruptController::kIfAddress + 4u) {
    const uint32_t reg = address & ~3u;
    if (reg == NDSInterruptController::kImeAddress ||
        reg == NDSInterruptController::kIeAddress) {
      const uint32_t oldValue = interrupts_.readRegister(cpu, reg);
      interrupts_.writeRegister(cpu, reg, merge(oldValue, reg));
      return true;
    }
    if (reg == NDSInterruptController::kIfAddress) {
      const unsigned shift = static_cast<unsigned>((address - reg) * 8u);
      interrupts_.writeRegister(cpu, reg, (value & byteMask) << shift);
      // The geometry FIFO interrupt is level-triggered.
      requestGeometryIrq();
      return true;
    }
  }

  if (address >= NDSTimer::kTimerBase &&
      address < NDSTimer::kTimerBase + 0x10u) {
    const uint32_t reg = address & ~3u;
    auto& timers = cpu == NDSInterruptController::Cpu::Arm9 ? arm9Timers_
                                                            : arm7Timers_;
    if (width == 4u) {
      timers.writeRegister(reg, static_cast<uint16_t>(value));
      timers.writeRegister(reg + 2u, static_cast<uint16_t>(value >> 16u));
    } else {
      const uint32_t half = address & ~1u;
      const uint16_t oldValue = timers.readRegister(half);
      timers.writeRegister(half, static_cast<uint16_t>(merge(oldValue, half)));
    }
    return true;
  }

  if (address >= NDSDMA::kDmaBase &&
      address < NDSDMA::kDmaBase + 0x30u) {
    auto& dma = cpu == NDSInterruptController::Cpu::Arm9 ? arm9Dma_ : arm7Dma_;
    const uint32_t offset = address - NDSDMA::kDmaBase;
    const uint32_t channelBase = NDSDMA::kDmaBase + (offset / 12u) * 12u;
    const uint32_t within = offset % 12u;
    const uint32_t reg = within < 4u ? channelBase
                        : within < 8u ? channelBase + 4u
                        : within < 10u ? channelBase + 8u
                                       : channelBase + 10u;
    const uint32_t aligned = reg;
    const uint32_t oldValue = dma.readRegister(reg);
    const uint32_t newValue = merge(oldValue, aligned);
    const uint16_t oldControl = dma.readControl(offset / 12u);
    if (width == 4u && reg == channelBase + 8u) {
      dma.writeRegister(reg, value & 0xFFFFu);
      dma.writeRegister(reg + 2u, value >> 16u);
    } else {
      dma.writeRegister(reg, newValue);
    }
    const uint16_t newControl = dma.readControl(offset / 12u);
    if ((oldControl & 0x8000u) == 0u && (newControl & 0x8000u) != 0u) {
      const uint8_t timing = cpu == NDSInterruptController::Cpu::Arm9
                                 ? static_cast<uint8_t>((newControl >> 11u) & 7u)
                                 : static_cast<uint8_t>((newControl >> 12u) & 3u);
      if (timing == 0u) triggerDma(0u, 0u);
      // The geometry FIFO is always empty, so its DMA can start at once.
      if (timing == 7u && cpu == NDSInterruptController::Cpu::Arm9)
        requestDmaEvent(DmaEvent::GeometryFifo);
    }
    return true;
  }

  if (address >= NDSIPC::kSyncAddress &&
      address < NDSIPC::kFifoControlAddress + 2u) {
    const uint32_t reg = address & ~1u;
    const uint16_t oldValue = reg == NDSIPC::kSyncAddress
                                  ? ipc_.readSync(cpu)
                                  : ipc_.readFifoControl(cpu);
    const uint16_t next = static_cast<uint16_t>(merge(oldValue, reg));
    if (reg == NDSIPC::kSyncAddress)
      ipc_.writeSync(cpu, next);
    else
      ipc_.writeFifoControl(cpu, next);
    return true;
  }
  if (address >= NDSIPC::kFifoSendAddress &&
      address < NDSIPC::kFifoSendAddress + 4u) {
    if (width == 4u && address == NDSIPC::kFifoSendAddress)
      ipc_.send(cpu, value);
    // FIFO data is a 32-bit write-only port; ignore narrower writes.
    return true;
  }
  return false;
}

void NDSConsole::requestGeometryIrq() {
  if (video_.threeD().fifoIrqPending())
    interrupts_.request(NDSInterruptController::Cpu::Arm9, 1u << 21u);
}

void NDSConsole::requestDmaEvent(DmaEvent event) {
  switch (event) {
    case DmaEvent::VBlank:
      triggerDma(1u, 1u);
      break;
    case DmaEvent::HBlank:
      triggerDma(2u, 0xFFu);
      break;
    case DmaEvent::DisplayStart:
      triggerDma(3u, 0xFFu);
      break;
    case DmaEvent::MainMemoryDisplay:
      triggerDma(4u, 0xFFu);
      break;
    case DmaEvent::GameCard:
      triggerDma(5u, 2u);
      break;
    case DmaEvent::GbaSlot:
      triggerDma(6u, 0xFFu);
      break;
    case DmaEvent::SoundFifo:
      triggerDma(0xFFu, 3u);
      break;
    case DmaEvent::GeometryFifo:
      triggerDma(7u, 0xFFu);
      break;
  }
}

void NDSConsole::triggerDma(uint8_t arm9Timing, uint8_t arm7Timing) {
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
  if (arm9Timing != 0xFFu) arm9Dma_.trigger(arm9Timing, read9, write9);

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
  if (arm7Timing != 0xFFu) arm7Dma_.trigger(arm7Timing, read7, write7);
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

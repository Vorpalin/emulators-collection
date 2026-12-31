#include "emulators/console/game_boy_advance/GBAConsole.hh"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <nlohmann/json.hpp>

#include "emulators/audio/gba_apu/GBAAPU.hh"
#include "emulators/controller/gba_controller/GBAController.hh"
#include "emulators/ppu/gba_ppu/GBAPPU.hh"

namespace {
constexpr uint32_t kCyclesPerFrame = 280896;
constexpr uint16_t kDispStat = 0x0004;
constexpr uint16_t kDispStatVBlank = 1u;
constexpr uint16_t kDispStatHBlank = 2u;
constexpr uint16_t kDispStatMatch = 4u;
constexpr uint16_t kDmaBase = 0x00B0;
constexpr uint16_t kTimerBase = 0x0100;
uint16_t io16(GBABus& bus, uint16_t offset) { return bus.io16(offset); }
void setIo16(GBABus& bus, uint16_t offset, uint16_t value) {
  bus.pokeIo16(offset, value);
}
uint32_t io32(GBABus& bus, uint16_t offset) { return bus.io32(offset); }
void setIo32(GBABus& bus, uint16_t offset, uint32_t value) {
  bus.pokeIo16(offset, static_cast<uint16_t>(value));
  bus.pokeIo16(offset + 2u, static_cast<uint16_t>(value >> 16u));
}
void raiseInterrupt(GBABus& bus, uint16_t mask) { bus.requestInterrupt(mask); }
}  // namespace

GBAConsole::GBAConsole() {
  bus_.setVideoWriteCallback([this]() {
    syncMachine();
    renderCurrentLine();
  });
  bus_.setSyncCallback([this]() { syncMachine(); });
  bus_.setCycleCallback(
      [this](unsigned cycles) { advanceMachineCycles(cycles); });
  ppu_.renderFrame();
}

bool GBAConsole::loadProgram(const uint8_t* data, std::size_t size) {
  if (!data || size == 0) return false;
  const auto contains = [data, size](const char* marker) {
    const std::size_t length = std::strlen(marker);
    return std::search(data, data + size, marker, marker + length) !=
           data + size;
  };
  GBABus::SaveType saveType = GBABus::SaveType::kNone;
  if (contains("FLASH1M_V"))
    saveType = GBABus::SaveType::kFlash128K;
  else if (contains("FLASH512_V") || contains("FLASH_V"))
    saveType = GBABus::SaveType::kFlash64K;
  else if (contains("SRAM_V"))
    saveType = GBABus::SaveType::kSram;
  else if (contains("EEPROM_V"))
    saveType = GBABus::SaveType::kEepromAuto;
  if (!bus_.loadRom(data, size, saveType)) return false;
  loaded_ = true;
  halted_ = false;
  reset();
  return true;
}

void GBAConsole::reset() {
  if (!loaded_) return;
  bus_.reset();
  // The web build ships no BIOS: start where the BIOS would leave the machine.
  GBABios::directBoot(bus_.cpu());
  frameCycles_ = 0;
  audioFrameStartCycle_ = 0;
  pendingCycles_ = 0;
  deferredCycles_ = 0;
  eventBudget_ = 0;
  ppuRenderedLineAbsolute_ = ~uint64_t{0};
  ppuRenderedX_ = 0;
  advancingCycles_ = false;
  tickingPeripherals_ = false;
  controller_.reset();
  timerCounter_.fill(0);
  timerReload_.fill(0);
  timerPrescalerRemainder_.fill(0);
  timerEnabled_.fill(false);
  dmaActive_.fill(0);
  apu_.reset();
  bus_.clearSoundFifo(0);
  bus_.clearSoundFifo(1);
  audio_.clear();
  ppu_.renderFrame();
}

void GBAConsole::setAudioSampleRate(int hz) {
  if (hz >= 8000 && hz <= 192000) sampleRate_ = hz;
}

void GBAConsole::setKey(int key, bool pressed) {
  controller_.setKey(key, pressed);
}

// Draws the current scanline up to the pixel being output now.
void GBAConsole::renderCurrentLine() {
  const uint64_t absoluteLine = frameCycles_ / 1232u;
  const auto line = static_cast<unsigned>(absoluteLine % 228u);
  if (line >= 160u) return;
  if (ppuRenderedLineAbsolute_ != absoluteLine) {
    ppuRenderedLineAbsolute_ = absoluteLine;
    ppuRenderedX_ = 0;
  }
  const auto pixelEnd = static_cast<unsigned>(
      std::min<uint64_t>(240u, (frameCycles_ % 1232u) / 4u));
  if (pixelEnd <= ppuRenderedX_) return;
  ppu_.renderSegment(line, ppuRenderedX_, pixelEnd);
  ppuRenderedX_ = pixelEnd;
}

void GBAConsole::advanceDisplayClock(unsigned cycles) {
  uint64_t remaining = cycles;
  while (remaining != 0u) {
    const uint64_t lineStart = (frameCycles_ / 1232u) * 1232u;
    const uint64_t nextLine = lineStart + 1232u;
    const uint64_t hcycle = frameCycles_ - lineStart;
    const uint64_t nextHblank = hcycle < 960u ? lineStart + 960u : nextLine;
    const uint64_t boundary = std::min(nextLine, nextHblank);
    const uint64_t elapsed = std::min(remaining, boundary - frameCycles_);
    frameCycles_ += elapsed;
    remaining -= elapsed;
    if (frameCycles_ % 1232u == 960u) renderCurrentLine();

    const uint32_t line = static_cast<uint32_t>((frameCycles_ / 1232u) % 228u);
    const uint32_t currentHcycle = static_cast<uint32_t>(frameCycles_ % 1232u);
    uint16_t status = io16(bus_, kDispStat);
    status = static_cast<uint16_t>(
        status & ~(kDispStatVBlank | kDispStatHBlank | kDispStatMatch));
    if (line >= 160u) status |= kDispStatVBlank;
    if (currentHcycle >= 960u) status |= kDispStatHBlank;
    const uint32_t compare = (status >> 8u) & 0xFFu;
    if (line == compare) status |= kDispStatMatch;
    bus_.setDisplayStatus(static_cast<uint16_t>(line), status);
    // Advance the APU at the same cycle boundary as bus writes and DMA.
    apu_.pushAudio(bus_, sampleRate_, frameCycles_ - audioFrameStartCycle_,
                   audio_);

    if (currentHcycle == 960u) {
      if (status & 0x10u) raiseInterrupt(bus_, 1u << 1u);
      for (unsigned channel = 0; channel < 4; ++channel) {
        const uint16_t base = static_cast<uint16_t>(kDmaBase + channel * 12u);
        const uint16_t control = io16(bus_, static_cast<uint16_t>(base + 10u));
        if ((control & 0x8000u) && ((control >> 12u) & 3u) == 2u)
          runDma(channel, 2u);
      }
    }
    if (currentHcycle == 0u && frameCycles_ != 0u) {
      if (line == 160u) {
        if (status & 0x08u) raiseInterrupt(bus_, 1u);
        for (unsigned channel = 0; channel < 4; ++channel) {
          const uint16_t base = static_cast<uint16_t>(kDmaBase + channel * 12u);
          const uint16_t control =
              io16(bus_, static_cast<uint16_t>(base + 10u));
          if ((control & 0x8000u) && ((control >> 12u) & 3u) == 1u)
            runDma(channel, 1u);
        }
      }
      if (line == compare && (status & 0x20u)) raiseInterrupt(bus_, 1u << 2u);
    }
  }
}

// Peripherals are event driven: cycles accumulate until something can happen
// (HBlank, end of line, timer overflow) or until the CPU touches I/O or video
// memory. Ticking them on every cycle is far too slow for real time.
void GBAConsole::advanceMachineCycles(unsigned cycles) {
  if (cycles == 0u) return;
  if (advancingCycles_) {  // Bus cycles of a DMA started by an event.
    runCycles(cycles);
    return;
  }
  deferredCycles_ += cycles;
  if (deferredCycles_ < eventBudget_) return;
  syncMachine();
  eventBudget_ = cyclesUntilEvent();
}

// Leaves the budget at zero so that the effect of a following register write
// is observed by the very next bus access.
void GBAConsole::syncMachine() {
  if (advancingCycles_) return;
  eventBudget_ = 0;
  if (deferredCycles_ == 0u) return;
  const unsigned cycles = deferredCycles_;
  deferredCycles_ = 0;
  advancingCycles_ = true;
  runCycles(cycles);
  advancingCycles_ = false;
}

void GBAConsole::runCycles(unsigned cycles) {
  advanceDisplayClock(cycles);
  // A timer-triggered DMA can re-enter the bus while timers are being updated:
  // defer those nested timer ticks until the current one finishes.
  if (tickingPeripherals_) {
    pendingCycles_ += cycles;
    return;
  }
  tickingPeripherals_ = true;
  tickPeripherals(cycles);
  while (pendingCycles_ != 0u) {
    const auto pending = static_cast<unsigned>(pendingCycles_);
    pendingCycles_ = 0;
    tickPeripherals(pending);
  }
  tickingPeripherals_ = false;
}

unsigned GBAConsole::cyclesUntilEvent() const {
  const auto hcycle = static_cast<unsigned>(frameCycles_ % 1232u);
  unsigned budget = (hcycle < 960u ? 960u : 1232u) - hcycle;
  constexpr unsigned divisors[4] = {1, 64, 256, 1024};
  for (unsigned i = 0; i < 4; ++i) {
    const uint16_t control = bus_.io16(kTimerBase + i * 4u + 2u);
    // Disabled timers and cascades cannot overflow on their own.
    if ((control & 0x80u) == 0 || (i != 0 && (control & 4u) != 0)) continue;
    const unsigned until =
        (0x10000u - timerCounter_[i]) * divisors[control & 3u] -
        timerPrescalerRemainder_[i];
    budget = std::min(budget, until);
  }
  return budget;
}

void GBAConsole::tickPeripherals(unsigned cycles) {
  // Timer reload values are latched on the enable edge. The visible counter
  // register is updated while running and must not be mistaken for the reload.
  constexpr uint32_t divisors[4] = {1, 64, 256, 1024};
  std::array<uint32_t, 4> overflows{};
  for (unsigned i = 0; i < 4; ++i) {
    const uint16_t control =
        io16(bus_, static_cast<uint16_t>(kTimerBase + i * 4 + 2));
    timerReload_[i] = bus_.timerReload(i);
    const bool enabled = (control & 0x80u) != 0;
    if (!enabled) {
      timerEnabled_[i] = false;
      timerReload_[i] = bus_.timerReload(i);
      timerCounter_[i] = timerReload_[i];
      timerPrescalerRemainder_[i] = 0;
      continue;
    }
    if (!timerEnabled_[i]) {
      timerReload_[i] = bus_.timerReload(i);
      timerCounter_[i] = timerReload_[i];
      timerPrescalerRemainder_[i] = 0;
      timerEnabled_[i] = true;
    }
    uint64_t increments = 0;
    if (i != 0 && (control & 4u))
      increments = overflows[i - 1];
    else {
      const uint32_t divisor = divisors[control & 3u];
      const uint64_t accumulated =
          static_cast<uint64_t>(timerPrescalerRemainder_[i]) + cycles;
      increments = accumulated / divisor;
      timerPrescalerRemainder_[i] =
          static_cast<uint32_t>(accumulated % divisor);
    }
    if (increments) {
      const uint32_t untilOverflow = 0x10000u - timerCounter_[i];
      if (increments < untilOverflow) {
        timerCounter_[i] = static_cast<uint16_t>(timerCounter_[i] + increments);
      } else {
        const uint64_t afterFirst = increments - untilOverflow;
        const uint32_t period = 0x10000u - timerReload_[i];
        overflows[i] = 1u + static_cast<uint32_t>(afterFirst / period);
        timerCounter_[i] =
            static_cast<uint16_t>(timerReload_[i] + afterFirst % period);
        if (control & 0x40u)
          raiseInterrupt(bus_, static_cast<uint16_t>(1u << (3u + i)));
      }
    }
    bus_.setTimerCounter(i, timerCounter_[i]);
  }

  // Timer overflow clocks Direct Sound and can request FIFO DMA.
  for (unsigned timer = 0; timer < 4; ++timer)
    if (overflows[timer])
      apu_.clockFifos(bus_, timer, overflows[timer],
                      [this](unsigned channel) { runDma(channel, 3u); });

  // Immediate DMA is started as soon as the enable bit is observed.
  for (unsigned channel = 0; channel < 4; ++channel) {
    const uint16_t base = static_cast<uint16_t>(kDmaBase + channel * 12u);
    const uint16_t control = io16(bus_, static_cast<uint16_t>(base + 10u));
    if ((control & 0x8000u) && ((control >> 12u) & 3u) == 0u &&
        !dmaActive_[channel])
      runDma(channel, 0u);
  }
}

void GBAConsole::runDma(unsigned channel, unsigned timing) {
  if (channel >= 4 || dmaActive_[channel]) return;
  const uint16_t base = static_cast<uint16_t>(kDmaBase + channel * 12u);
  const uint16_t control = io16(bus_, static_cast<uint16_t>(base + 10u));
  if ((control & 0x8000u) == 0 || ((control >> 12u) & 3u) != timing) return;
  dmaActive_[channel] = 1;
  bus_.invalidateSequentialAccess();
  const uint32_t programmedDestination =
      io32(bus_, static_cast<uint16_t>(base + 4u)) & ~3u;
  const bool fifoTransfer = timing == 3u && channel >= 1u && channel <= 2u &&
                            (programmedDestination == 0x040000A0u ||
                             programmedDestination == 0x040000A4u);
  const unsigned width = fifoTransfer ? 4u : ((control & 0x0400u) ? 4u : 2u);
  uint32_t count =
      fifoTransfer ? 4u : io16(bus_, static_cast<uint16_t>(base + 8u));
  if (count == 0) count = channel == 3u ? 0x10000u : 0x4000u;
  uint32_t source = io32(bus_, base) & (width == 4u ? ~3u : ~1u);
  uint32_t destination =
      io32(bus_, static_cast<uint16_t>(base + 4u)) & (width == 4u ? ~3u : ~1u);
  const auto isEepromAddress = [](uint32_t address) {
    return address >= 0x0DFFFF00u && address < 0x0E000000u;
  };
  if (isEepromAddress(source) || isEepromAddress(destination))
    bus_.configureEepromFromDmaCount(count);
  dmaSource_[channel] = source;
  dmaDest_[channel] = destination;
  dmaCount_[channel] = count;
  const unsigned sourceMode = (control >> 7u) & 3u;
  const unsigned destinationMode = fifoTransfer ? 2u : ((control >> 5u) & 3u);
  if (fifoTransfer) destination = programmedDestination;
  for (uint32_t n = 0; n < count; ++n) {
    if (width == 4u)
      bus_.write32(destination, bus_.read32(source));
    else
      bus_.write16(destination, bus_.read16(source));
    if (sourceMode == 0u || sourceMode == 3u)
      source += width;
    else if (sourceMode == 1u)
      source -= width;
    if (destinationMode == 0u || destinationMode == 3u)
      destination += width;
    else if (destinationMode == 1u)
      destination -= width;
  }
  setIo32(bus_, base, source);
  dmaSource_[channel] = source;
  dmaDest_[channel] = destination;
  dmaCount_[channel] = 0;
  if (!fifoTransfer && destinationMode != 3u)
    setIo32(bus_, static_cast<uint16_t>(base + 4u), destination);
  if (control & 0x4000u)
    raiseInterrupt(bus_, static_cast<uint16_t>(1u << (8u + channel)));
  const bool repeat = (control & 0x0200u) != 0 && timing != 0u;
  if (!repeat) {
    setIo16(bus_, static_cast<uint16_t>(base + 10u),
            static_cast<uint16_t>(control & ~0x8000u));
  } else if (destinationMode == 3u && !fifoTransfer) {
    const uint32_t reload = io32(bus_, static_cast<uint16_t>(base + 4u));
    setIo32(bus_, static_cast<uint16_t>(base + 4u), reload);
  }
  dmaActive_[channel] = 0;
  bus_.invalidateSequentialAccess();
}

void GBAConsole::stepFrame() {
  audio_.clear();
  audioFrameStartCycle_ = frameCycles_;
  if (!loaded_ || halted_) return;
  pendingCycles_ = 0;
  advancingCycles_ = false;
  tickingPeripherals_ = false;
  const uint64_t targetFrame =
      (frameCycles_ / kCyclesPerFrame + 1u) * kCyclesPerFrame;
  constexpr unsigned kMaxInstructions = 400000;
  unsigned instructions = 0;
  while (frameCycles_ < targetFrame && instructions++ < kMaxInstructions) {
    const uint64_t previous = frameCycles_ + deferredCycles_;
    try {
      bus_.step();
    } catch (...) {
      halted_ = true;
      break;
    }
    if (frameCycles_ + deferredCycles_ == previous) advanceMachineCycles(1u);
  }
  syncMachine();
}

bool GBAConsole::hasBattery() const {
  return loaded_ && !bus_.saveData().empty();
}
std::vector<uint8_t> GBAConsole::saveRam() const { return bus_.saveData(); }
bool GBAConsole::loadRam(const uint8_t* data, std::size_t size) {
  if (!loaded_ || !data || size != bus_.saveData().size()) return false;
  return bus_.loadSaveData(data, size);
}
bool GBAConsole::consumeRamDirty() {
  return loaded_ && bus_.consumeSaveDirty();
}

std::string GBAConsole::saveState() const {
  nlohmann::json j;
  const auto cpu = bus_.cpu().state();
  j["version"] = 3;
  j["cpu"]["cpsr"] = cpu.cpsr;
  j["cpu"]["registers"] = cpu.registers;
  j["cpu"]["user_bank"] = cpu.userR8R14;
  j["cpu"]["fiq_bank"] = cpu.fiqR8R14;
  j["cpu"]["exception_banks"] = nlohmann::json::array();
  for (const auto& bank : cpu.exceptionBanks)
    j["cpu"]["exception_banks"].push_back(
        {{"r13r14", bank.r13r14}, {"spsr", bank.spsr}});
  j["ewram"] = bus_.ewram();
  j["iwram"] = bus_.iwram();
  j["vram"] = bus_.vram();
  j["palette"] = bus_.paletteRam();
  j["oam"] = bus_.oam();
  j["io"] = bus_.io();
  j["save"] = bus_.saveData();
  j["keys"] = controller_.keys();
  j["frame_cycles"] = frameCycles_;
  j["halted"] = halted_;
  j["cpu_halted"] = bus_.cpuHalted();
  j["timers"]["counter"] = timerCounter_;
  j["timers"]["reload"] = timerReload_;
  j["timers"]["prescaler"] = timerPrescalerRemainder_;
  j["timers"]["enabled"] = timerEnabled_;
  j["dma"]["active"] = dmaActive_;
  j["dma"]["source"] = dmaSource_;
  j["dma"]["destination"] = dmaDest_;
  j["dma"]["count"] = dmaCount_;
  j["square_phase"] = apu_.squarePhase();
  const auto& apuState = apu_.state();
  j["apu"]["sequencer_cycles"] = apuState.sequencerCycles;
  j["apu"]["sequencer_step"] = apuState.sequencerStep;
  j["apu"]["wave_position"] = apuState.wavePosition;
  j["apu"]["noise_lfsr"] = apuState.noiseLfsr;
  j["apu"]["noise_phase"] = apuState.noisePhase;
  j["apu"]["previous_control"] = apuState.previousControl;
  j["apu"]["channels"] = nlohmann::json::array();
  for (const auto& channel : apuState.channels) {
    j["apu"]["channels"].push_back(
        {{"phase", channel.phase},
         {"frequency", channel.frequency},
         {"length", channel.length},
         {"envelope_volume", channel.envelopeVolume},
         {"envelope_timer", channel.envelopeTimer},
         {"sweep_timer", channel.sweepTimer},
         {"sweep_shadow", channel.sweepShadow},
         {"enabled", channel.enabled},
         {"envelope_increase", channel.envelopeIncrease},
         {"sweep_negate_used", channel.sweepNegateUsed}});
  }
  const auto fifo = bus_.soundFifoState();
  j["sound_fifo"]["data"] = fifo.data;
  j["sound_fifo"]["read"] = fifo.read;
  j["sound_fifo"]["write"] = fifo.write;
  j["sound_fifo"]["count"] = fifo.count;
  j["sound_current_sample"] = apu_.currentSamples();
  return j.dump();
}

bool GBAConsole::loadState(const std::string& json) {
  if (!loaded_) return false;
  try {
    const auto j = nlohmann::json::parse(json);
    const int stateVersion = j.at("version").get<int>();
    if (stateVersion != 2 && stateVersion != 3) return false;
    ARM7TDMI::State cpu;
    cpu.cpsr = j.at("cpu").at("cpsr").get<uint32_t>();
    cpu.registers = j.at("cpu").at("registers").get<std::array<uint32_t, 16>>();
    cpu.userR8R14 = j.at("cpu").at("user_bank").get<std::array<uint32_t, 7>>();
    cpu.fiqR8R14 = j.at("cpu").at("fiq_bank").get<std::array<uint32_t, 7>>();
    const auto banks = j.at("cpu").at("exception_banks");
    if (banks.size() != cpu.exceptionBanks.size()) return false;
    for (std::size_t i = 0; i < cpu.exceptionBanks.size(); ++i) {
      cpu.exceptionBanks[i].r13r14 =
          banks[i].at("r13r14").get<std::array<uint32_t, 2>>();
      cpu.exceptionBanks[i].spsr = banks[i].at("spsr").get<uint32_t>();
    }
    // Vectors keep these large blocks off the (small) WebAssembly stack and
    // avoid instantiating a converter per std::array element.
    const auto bytes = [&j](const char* key) {
      return j.at(key).get<std::vector<uint8_t>>();
    };
    const auto ewram = bytes("ewram");
    const auto iwram = bytes("iwram");
    const auto vram = bytes("vram");
    const auto palette = bytes("palette");
    const auto oam = bytes("oam");
    const auto io = bytes("io");
    if (io.size() != GBABus::kIoSize) return false;
    const auto saved = j.at("save").get<std::vector<uint8_t>>();
    if (!bus_.cpu().restoreState(cpu) ||
        !bus_.restoreMemory(ewram.data(), ewram.size(), iwram.data(),
                            iwram.size(), vram.data(), vram.size(),
                            palette.data(), palette.size(), oam.data(),
                            oam.size()) ||
        !bus_.restoreIo(io.data(), io.size()) ||
        !bus_.loadSaveData(saved.data(), saved.size()))
      return false;
    controller_.restoreKeys(j.at("keys").get<uint16_t>());
    bus_.setCpuHalted(j.value("cpu_halted", false));
    frameCycles_ = j.at("frame_cycles").get<uint64_t>();
    audioFrameStartCycle_ = frameCycles_;
    ppuRenderedLineAbsolute_ = ~uint64_t{0};
    ppuRenderedX_ = 0;
    halted_ = j.value("halted", false);
    timerCounter_ = j.at("timers").at("counter").get<std::array<uint16_t, 4>>();
    timerReload_ = j.at("timers").at("reload").get<std::array<uint16_t, 4>>();
    bus_.restoreTimerReload(timerReload_);
    timerPrescalerRemainder_ =
        j.at("timers").at("prescaler").get<std::array<uint32_t, 4>>();
    if (stateVersion >= 3) {
      timerEnabled_ = j.at("timers").at("enabled").get<std::array<bool, 4>>();
    } else {
      for (unsigned i = 0; i < 4; ++i)
        timerEnabled_[i] = (io[0x102u + i * 4u] & 0x80u) != 0;
    }
    dmaActive_ = j.at("dma").at("active").get<std::array<uint8_t, 4>>();
    dmaSource_ = j.at("dma").at("source").get<std::array<uint32_t, 4>>();
    dmaDest_ = j.at("dma").at("destination").get<std::array<uint32_t, 4>>();
    dmaCount_ = j.at("dma").at("count").get<std::array<uint32_t, 4>>();
    const auto squarePhase = j.value("square_phase", std::array<double, 2>{});
    if (j.contains("sound_fifo")) {
      GBABus::SoundFifoState fifo;
      fifo.data = j.at("sound_fifo").at("data").get<decltype(fifo.data)>();
      fifo.read = j.at("sound_fifo").at("read").get<decltype(fifo.read)>();
      fifo.write = j.at("sound_fifo").at("write").get<decltype(fifo.write)>();
      fifo.count = j.at("sound_fifo").at("count").get<decltype(fifo.count)>();
      if (!bus_.restoreSoundFifoState(fifo)) return false;
    }
    const auto soundSamples =
        j.value("sound_current_sample", std::array<int8_t, 2>{});
    apu_.restoreState(squarePhase, soundSamples);
    if (j.contains("apu")) {
      GBAAPU::State restored = apu_.state();
      restored.sequencerCycles = j.at("apu").value("sequencer_cycles", 0u);
      restored.sequencerStep = j.at("apu").value("sequencer_step", uint8_t{0});
      restored.wavePosition = j.at("apu").value("wave_position", uint8_t{0});
      restored.noiseLfsr = j.at("apu").value("noise_lfsr", uint16_t{0x7FFF});
      restored.noisePhase = j.at("apu").value("noise_phase", uint64_t{0});
      if (j.at("apu").contains("previous_control"))
        restored.previousControl =
            j.at("apu").at("previous_control").get<std::array<uint16_t, 4>>();
      const auto& channels = j.at("apu").at("channels");
      if (channels.size() != restored.channels.size()) return false;
      for (std::size_t i = 0; i < restored.channels.size(); ++i) {
        auto& channel = restored.channels[i];
        const auto& saved = channels[i];
        channel.phase = saved.at("phase").get<uint32_t>();
        channel.frequency = saved.at("frequency").get<uint16_t>();
        channel.length = saved.at("length").get<uint16_t>();
        channel.envelopeVolume = saved.at("envelope_volume").get<uint8_t>();
        channel.envelopeTimer = saved.at("envelope_timer").get<uint8_t>();
        channel.sweepTimer = saved.at("sweep_timer").get<uint8_t>();
        channel.sweepShadow = saved.at("sweep_shadow").get<int16_t>();
        channel.enabled = saved.at("enabled").get<bool>();
        channel.envelopeIncrease = saved.at("envelope_increase").get<bool>();
        channel.sweepNegateUsed = saved.at("sweep_negate_used").get<bool>();
      }
      apu_.restoreState(restored);
    }
    ppu_.renderFrame();
    return true;
  } catch (...) {
    return false;
  }
}

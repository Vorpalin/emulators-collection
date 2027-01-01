#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "emulators/audio/gba_apu/GBAAPU.hh"
#include "emulators/bus/gba_bus/GBABus.hh"
#include "emulators/console/Console.hh"
#include "emulators/controller/gba_controller/GBAController.hh"
#include "emulators/ppu/gba_ppu/GBAPPU.hh"

/** First-party GBA machine integration. */
class GBAConsole final : public Console {
 public:
  static constexpr int kWidth = 240;
  static constexpr int kHeight = 160;
  enum Key : int {
    kA = 0,
    kB = 1,
    kSelect = 2,
    kStart = 3,
    kRight = 4,
    kLeft = 5,
    kUp = 6,
    kDown = 7,
    kR = 8,
    kL = 9
  };

  GBAConsole();
  bool loadProgram(const uint8_t* data, std::size_t size) override;
  void reset() override;
  void stepFrame() override;
  // Gives native hosts and tests access to the memory map.
  GBABus& bus() { return bus_; }
  bool isHalted() const override { return halted_; }
  void setKey(int key, bool pressed) override;
  int width() const override { return kWidth; }
  int height() const override { return kHeight; }
  const uint8_t* framebuffer() const override { return ppu_.framebuffer(); }
  void setAudioSampleRate(int hz) override;
  std::size_t audioFrameCount() const override { return audio_.size() / 2; }
  const float* audioSamples() const override { return audio_.data(); }
  std::string saveState() const override;
  bool loadState(const std::string& json) override;
  bool hasBattery() const override;
  std::vector<uint8_t> saveRam() const override;
  bool loadRam(const uint8_t* data, std::size_t size) override;
  bool consumeRamDirty() override;

 private:
  void tickPeripherals(unsigned cycles);
  void advanceMachineCycles(unsigned cycles);
  void syncMachine();
  void runCycles(unsigned cycles);
  unsigned cyclesUntilEvent() const;
  void renderCurrentLine();
  void advanceDisplayClock(unsigned cycles);
  void runDma(unsigned channel, unsigned timing);

  GBABus bus_;
  GBAPPU ppu_{bus_};
  GBAController controller_{bus_};
  GBAAPU apu_;
  bool loaded_ = false;
  bool halted_ = false;
  int sampleRate_ = 48000;
  uint64_t frameCycles_ = 0;
  uint64_t audioFrameStartCycle_ = 0;
  uint64_t pendingCycles_ = 0;
  unsigned deferredCycles_ = 0;
  unsigned eventBudget_ = 0;
  uint64_t ppuRenderedLineAbsolute_ = ~uint64_t{0};
  unsigned ppuRenderedX_ = 0;
  bool advancingCycles_ = false;
  bool tickingPeripherals_ = false;
  std::vector<float> audio_;
  std::array<uint16_t, 4> timerCounter_{};
  std::array<uint16_t, 4> timerReload_{};
  std::array<uint32_t, 4> timerPrescalerRemainder_{};
  std::array<bool, 4> timerEnabled_{};
  std::array<uint8_t, 4> dmaActive_{};
  std::array<uint32_t, 4> dmaSource_{};
  std::array<uint32_t, 4> dmaDest_{};
  std::array<uint32_t, 4> dmaCount_{};
};

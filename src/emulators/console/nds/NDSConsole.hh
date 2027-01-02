#pragma once

#include <array>
#include <vector>

#include "emulators/audio/nds_apu/NDSAPU.hh"
#include "emulators/bus/nds_arm9_memory/NDSARM9Memory.hh"
#include "emulators/bios/nds_hle/NDSHleBios.hh"
#include "emulators/bus/nds_bus/NDSBus.hh"
#include "emulators/cartridge/nds_backup/NDSBackup.hh"
#include "emulators/console/Console.hh"
#include "emulators/cpu/nds_arm7/NDSARM7.hh"
#include "emulators/cpu/nds_arm9/NDSARM9.hh"
#include "emulators/dma/nds_dma/NDSDMA.hh"
#include "emulators/ipc/nds_ipc/NDSIPC.hh"
#include "emulators/math/nds_math/NDSMath.hh"
#include "emulators/cpu/nds_cp15/NDSCP15.hh"
#include "emulators/ppu/nds_video/NDSVideo.hh"
#include "emulators/rtc/nds_rtc/NDSRTC.hh"
#include "emulators/scheduler/nds_scheduler/NDSScheduler.hh"

/**
 * @brief First machine-level integration of the Nintendo DS components.
 *
 * Programs are direct-booted from the cartridge header, without BIOS. Core
 * interrupt, timer, DMA and IPC register paths are connected to the shared bus;
 * cycle-accurate arbitration and save states remain unsupported.
 */
class NDSConsole : public Console {
 public:
  enum class DmaEvent : uint8_t {
    VBlank, HBlank, DisplayStart, MainMemoryDisplay, GameCard, GbaSlot,
    SoundFifo, GeometryFifo
  };

  NDSConsole();
  void requestDmaEvent(DmaEvent event);

  bool loadProgram(const uint8_t* data, std::size_t size) override;
  /// Load a user-provided, exact-size BIOS image for one processor.
  bool loadBios(NDSBus::Cpu cpu, const uint8_t* data, std::size_t size);
  void reset() override;
  void stepFrame() override;
  bool isHalted() const override { return rom_.empty(); }
  void setKey(int key, bool pressed) override;
  void setPointer(std::size_t displayId, int x, int y, bool pressed) override;

  int width() const override { return NDSVideo::kWidth; }
  int height() const override { return NDSVideo::kFrameHeight; }
  const uint8_t* framebuffer() const override { return rgba_.data(); }
  std::size_t displayCount() const override { return 2; }
  DisplayInfo displayInfo(std::size_t displayId) const override;
  const uint8_t* displayFramebuffer(std::size_t displayId) const override;

  void setAudioSampleRate(int hz) override;
  std::size_t audioFrameCount() const override { return audio_.size() / 2; }
  const float* audioSamples() const override { return audio_.data(); }

  std::string saveState() const override { return {}; }
  bool loadState(const std::string&) override { return false; }

  bool hasBattery() const override { return true; }
  std::vector<uint8_t> saveRam() const override { return backup_.data(); }
  bool loadRam(const uint8_t* data, std::size_t size) override {
    return backup_.load(data, size);
  }
  bool consumeRamDirty() override { return backup_.consumeDirty(); }

  /// Boot state for diagnostic tools.
  struct CpuReport {
    uint32_t pc = 0;
    bool halted = false;
    uint32_t undefinedCount = 0;
    uint32_t firstUndefinedPc = 0;
    std::array<uint32_t, 32> biosCalls{};
  };
  CpuReport report(NDSBus::Cpu cpu);

  NDS3DEngine& threeD() { return video_.threeD(); }
  NDSBus& bus() { return bus_; }
  const NDSBus& bus() const { return bus_; }

 private:
  NDSBus bus_;
  NDSCP15 cp15_;
  NDSARM9Memory arm9Memory_{bus_, cp15_};
  NDSARM9 arm9_;
  NDSARM7 arm7_{bus_};
  NDSInterruptController interrupts_;
  NDSDMA arm9Dma_{interrupts_, NDSInterruptController::Cpu::Arm9};
  NDSDMA arm7Dma_{interrupts_, NDSInterruptController::Cpu::Arm7};
  NDSIPC ipc_{interrupts_};
  NDSTimer arm9Timers_{interrupts_, NDSInterruptController::Cpu::Arm9};
  NDSTimer arm7Timers_{interrupts_, NDSInterruptController::Cpu::Arm7};
  NDSScheduler scheduler_{arm9Timers_, arm7Timers_};
  NDSAPU apu_;
  NDSMath math_;
  NDSBackup backup_;
  NDSRTC rtc_;
  NDSVideo video_;
  NDSVideo::Frame frame_{};
  std::array<uint8_t, NDSVideo::kWidth * NDSVideo::kFrameHeight * 4> rgba_{};
  std::vector<uint8_t> rom_;
  std::vector<float> audio_;
  int sampleRate_ = 48000;
  std::array<uint16_t, 2> displayStatus_{};
  std::array<unsigned, 2> busWaitCycles_{};
  std::array<uint16_t, 2> displayVCount_{};

  void convertFrame();
  bool readIo(NDSBus::Cpu cpu, uint32_t address, unsigned width,
              uint32_t& value);
  bool writeIo(NDSBus::Cpu cpu, uint32_t address, unsigned width, uint32_t value);
  void requestGeometryIrq();
  NDSHleBios::State hle9_;
  NDSHleBios::State hle7_;
  bool hleActive_ = false;
  void attachBiosHandlers();
  void directBootMemory();
  unsigned stepCpu(NDSBus::Cpu cpu);
  void triggerDma(uint8_t arm9Timing, uint8_t arm7Timing = 0xFFu);
};

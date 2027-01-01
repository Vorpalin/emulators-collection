#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "emulators/bus/gba_bus/GBABios.hh"
#include "emulators/cpu/ARM7TDMI/ARM7TDMI.hh"

/** GBA physical memory map and ARM7TDMI bus adapter. */
class GBABus {
 public:
  static constexpr std::size_t kBiosSize = 0x4000;
  static constexpr std::size_t kEwramSize = 0x40000;
  static constexpr std::size_t kIwramSize = 0x8000;
  static constexpr std::size_t kIoSize = 0x400;
  static constexpr std::size_t kPaletteSize = 0x400;
  static constexpr std::size_t kVramSize = 0x18000;
  static constexpr std::size_t kOamSize = 0x400;

  enum class SaveType {
    kNone,
    kSram,
    kFlash64K,
    kFlash128K,
    kEeprom512B,
    kEeprom8K,
    kEepromAuto
  };
  struct SoundFifoState {
    std::array<std::array<int8_t, 32>, 2> data{};
    std::array<unsigned, 2> read{};
    std::array<unsigned, 2> write{};
    std::array<unsigned, 2> count{};
  };

  using CycleCallback = std::function<void(unsigned)>;
  GBABus();
  void setCycleCallback(CycleCallback callback) {
    cycleCallback_ = std::move(callback);
  }
  void advanceInternalCycles(unsigned cycles);

  bool loadBios(const uint8_t* data, std::size_t size);
  bool loadRom(const uint8_t* data, std::size_t size,
               SaveType saveType = SaveType::kSram);
  void reset();

  uint8_t read8(uint32_t address);
  uint16_t read16(uint32_t address);
  uint32_t read32(uint32_t address);
  void write8(uint32_t address, uint8_t value);
  void write16(uint32_t address, uint16_t value);
  void write32(uint32_t address, uint32_t value);
  uint64_t accessCycles() const { return accessCycles_; }
  // DMA changes bus ownership; the next CPU transfer starts a new sequence.
  void invalidateSequentialAccess() { hasLastAccess_ = false; }
  void requestInterrupt(uint16_t mask);
  uint16_t timerReload(unsigned index) const;
  void setTimerCounter(unsigned index, uint16_t value);
  void restoreTimerReload(const std::array<uint16_t, 4>& values);
  void setKeyInput(uint16_t activeLowKeys);
  unsigned soundFifoLevel(unsigned fifo) const;
  int8_t popSoundFifo(unsigned fifo);
  void clearSoundFifo(unsigned fifo);
  SoundFifoState soundFifoState() const;
  bool restoreSoundFifoState(const SoundFifoState& state);

  ARM7TDMI& cpu() { return cpu_; }
  const ARM7TDMI& cpu() const { return cpu_; }
  // Executes one instruction, or idles while the CPU is halted.
  void step();
  // Halts the CPU until an enabled interrupt is requested (HALTCNT).
  void halt() { cpuHalted_ = true; }
  bool cpuHalted() const { return cpuHalted_; }
  void setCpuHalted(bool halted) { cpuHalted_ = halted; }

  // Register access for the peripherals: no wait states, no bus side effects.
  uint16_t io16(uint32_t offset) const;
  uint32_t io32(uint32_t offset) const;
  void pokeIo16(uint32_t offset, uint16_t value);
  // VCOUNT and the DISPSTAT flag bits are read-only for the CPU.
  void setDisplayStatus(uint16_t line, uint16_t flags);

  const std::array<uint8_t, kEwramSize>& ewram() const { return ewram_; }
  const std::array<uint8_t, kIwramSize>& iwram() const { return iwram_; }
  const std::array<uint8_t, kVramSize>& vram() const { return vram_; }
  const std::array<uint8_t, kPaletteSize>& paletteRam() const {
    return palette_;
  }
  // Called before video memory or a display register changes.
  void setVideoWriteCallback(std::function<void()> callback) {
    videoWriteCallback_ = std::move(callback);
  }
  // Called when a DMA channel goes from disabled to enabled: the hardware
  // latches its addresses at that moment.
  void setDmaEnableCallback(std::function<void(unsigned)> callback) {
    dmaEnableCallback_ = std::move(callback);
  }
  void setSyncCallback(std::function<void()> callback) {
    syncCallback_ = std::move(callback);
  }
  const std::array<uint8_t, kOamSize>& oam() const { return oam_; }
  const std::array<uint8_t, kIoSize>& io() const { return io_; }
  bool restoreIo(const uint8_t* data, std::size_t size);
  bool restoreMemory(const uint8_t* ewram, std::size_t ewramSize,
                     const uint8_t* iwram, std::size_t iwramSize,
                     const uint8_t* vram, std::size_t vramSize,
                     const uint8_t* palette, std::size_t paletteSize,
                     const uint8_t* oam, std::size_t oamSize);
  const std::vector<uint8_t>& saveData() const { return save_; }
  bool loadSaveData(const uint8_t* data, std::size_t size);
  bool consumeSaveDirty();
  bool configureEepromFromDmaCount(unsigned count);

 private:
  uint8_t readMapped8(uint32_t address);
  void writeMapped8(uint32_t address, uint8_t value);
  uint8_t readSave(uint32_t address);
  void writeSave(uint32_t address, uint8_t value);
  uint8_t readEepromBit();
  void writeEepromBit(uint8_t value);
  void flashCommand(uint32_t address, uint8_t value);
  static uint32_t rotateRight(uint32_t value, unsigned amount);
  unsigned chargeAccess(uint32_t address, unsigned width);
  void updateInterruptLines();

  CycleCallback cycleCallback_{};
  std::function<void()> syncCallback_{};
  std::function<void(unsigned)> dmaEnableCallback_{};
  std::function<void()> videoWriteCallback_{};
  void notifyVideoWrite(uint32_t address);
  ARM7TDMI cpu_;
  std::array<uint8_t, kBiosSize> bios_{};
  std::array<uint8_t, kEwramSize> ewram_{};
  std::array<uint8_t, kIwramSize> iwram_{};
  std::array<uint8_t, kIoSize> io_{};
  std::array<uint8_t, kPaletteSize> palette_{};
  std::array<uint8_t, kVramSize> vram_{};
  std::array<uint8_t, kOamSize> oam_{};
  std::vector<uint8_t> rom_;
  std::vector<uint8_t> save_;
  bool saveDirty_ = false;
  uint64_t accessCycles_ = 0;
  uint32_t lastAccessAddress_ = 0;
  uint32_t lastAccessRegion_ = 0xFFFFFFFFu;
  unsigned lastAccessWidth_ = 0;
  bool hasLastAccess_ = false;
  SaveType saveType_ = SaveType::kNone;
  uint32_t openBus_ = 0;
  uint32_t biosLatch_ = 0;
  std::array<uint16_t, 4> timerReload_{};
  bool biosLoaded_ = false;
  bool cpuHalted_ = false;
  GBABios hle_{*this};
  bool flashIdMode_ = false;
  uint8_t flashCommandState_ = 0;
  uint8_t flashBank_ = 0;
  bool flashEraseArmed_ = false;
  std::vector<uint8_t> eepromInput_;
  std::vector<uint8_t> eepromOutput_;
  std::size_t eepromOutputBit_ = 0;
  std::array<std::array<int8_t, 32>, 2> soundFifos_{};
  std::array<unsigned, 2> soundFifoRead_{};
  std::array<unsigned, 2> soundFifoWrite_{};
  std::array<unsigned, 2> soundFifoCount_{};
};

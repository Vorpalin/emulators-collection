#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <deque>
#include <vector>

#include "emulators/firmware/nds_firmware/NDSFirmware.hh"

/// Fixed-size byte buffer kept on the heap, so that a bus (and the machine that
/// owns it) can safely live on the stack.
template <std::size_t Size>
class NDSHeapBuffer {
 public:
  void fill(uint8_t value) { bytes_.assign(Size, value); }
  uint8_t& operator[](std::size_t index) { return bytes_[index]; }
  const uint8_t& operator[](std::size_t index) const { return bytes_[index]; }

 private:
  std::vector<uint8_t> bytes_ = std::vector<uint8_t>(Size);
};

/// First-pass Nintendo DS physical memory bus shared by the ARM9 and ARM7.
class NDSBus {
 public:
  enum class Cpu : uint8_t { Arm9, Arm7 };

  static constexpr uint32_t kMainRamBase = 0x02000000u;
  static constexpr std::size_t kMainRamSize = 4u * 1024u * 1024u;
  static constexpr uint32_t kSharedWramBase = 0x03000000u;
  static constexpr std::size_t kSharedWramSize = 32u * 1024u;
  static constexpr uint32_t kArm7WramBase = 0x03800000u;
  static constexpr std::size_t kArm7WramSize = 64u * 1024u;
  static constexpr uint32_t kIoBase = 0x04000000u;
  static constexpr std::size_t kIoSize = 8u * 1024u;
  static constexpr uint32_t kLcdcVramBase = 0x06800000u;
  static constexpr std::size_t kLcdcVramWindowSize = 0x000A4000u;
  static constexpr uint32_t kBgVramBase = 0x06000000u;
  static constexpr uint32_t kObjVramBase = 0x06400000u;
  static constexpr uint32_t kBgVramBBase = 0x06200000u;
  static constexpr uint32_t kObjVramBBase = 0x06600000u;
  static constexpr uint32_t kArm7VramBase = 0x06000000u;

  using AccessObserver = std::function<void(Cpu, uint32_t, unsigned, bool, unsigned)>;
  using IoRead = std::function<bool(Cpu, uint32_t, unsigned, uint32_t&)>;
  using IoWrite = std::function<bool(Cpu, uint32_t, unsigned, uint32_t)>;
  void setIoCallbacks(IoRead read, IoWrite write);
  void setAccessObserver(AccessObserver observer);

  NDSBus();

  void reset();
  void setKeyState(unsigned key, bool pressed);
  void setTouchState(unsigned x, unsigned y, bool pressed);
  void setKeyIrqCallback(std::function<void()> callback);
  /// Identifier reported by the emulated game card (Macronix, 16 MB).
  static constexpr uint32_t kCartridgeChipId = 0x00000FC2u;
  void setGameCardReadCallback(std::function<void()> callback);
  bool loadCartridgeRom(const uint8_t* data, std::size_t size);
  bool loadBios(Cpu cpu, const uint8_t* data, std::size_t size);
  std::size_t biosSize(Cpu cpu) const;
  std::size_t cartridgeRomSize() const { return cartridgeRom_.size(); }
  uint8_t sharedWramControl() const { return sharedWramControl_; }
  uint8_t vramStatus() const { return vramStatus_; }
  uint8_t readVramBankByte(unsigned bank, std::size_t offset) const;
  void writeVramBankByte(unsigned bank, std::size_t offset, uint8_t value);
  bool popDisplayFifoPixel(uint16_t& pixel);
  uint8_t readTextureVramByte(unsigned slot, std::size_t offset) const;
  uint8_t readTexturePaletteByte(unsigned slot, std::size_t offset) const;
  uint8_t readExtendedPaletteByte(bool engineB, bool object, unsigned slot,
                                  std::size_t offset) const;
  uint8_t readPaletteByte(std::size_t offset) const;
  uint8_t readOamByte(std::size_t offset) const;
  void setSharedWramControl(uint8_t value) {
    sharedWramControl_ = value & 0x3u;
  }

  uint8_t read8(Cpu cpu, uint32_t address) const;
  uint16_t read16(Cpu cpu, uint32_t address) const;
  uint32_t read32(Cpu cpu, uint32_t address) const;
  void write8(Cpu cpu, uint32_t address, uint8_t value);
  void write16(Cpu cpu, uint32_t address, uint16_t value);
  void write32(Cpu cpu, uint32_t address, uint32_t value);

 private:
  NDSHeapBuffer<kMainRamSize> mainRam_;
  std::vector<uint8_t> cartridgeRom_;
  std::deque<uint16_t> displayFifo_;
  mutable std::size_t cardDataPosition_ = 0;
  uint8_t cardCommand_ = 0;
  uint8_t cardDataByte(std::size_t position) const;
  mutable std::size_t cardDataRemaining_ = 0;
  std::vector<uint8_t> arm9Bios_;
  std::vector<uint8_t> arm7Bios_;
  std::array<uint8_t, kSharedWramSize> sharedWram_{};
  std::array<uint8_t, kArm7WramSize> arm7Wram_{};
  std::array<uint8_t, kIoSize> io_{};
  std::array<uint8_t, 0x800u> palette_{};
  std::array<uint8_t, 0x800u> oam_{};
  // Physical banks A-I; each slot uses the largest bank size (128 KiB).
  // Smaller banks use only the prefix matching their hardware capacity.
  std::vector<std::array<uint8_t, 0x20000u>> vramBanks_ =
      std::vector<std::array<uint8_t, 0x20000u>>(9);
  uint16_t keyInput_ = 0x03FFu;
  uint16_t touchX_ = 0x0200u;
  uint16_t touchY_ = 0x0200u;
  bool touchPressed_ = false;
  uint8_t spiData_ = 0xFFu;
  NDSFirmware firmware_;
  uint8_t touchResponseLow_ = 0u;
  bool touchLowPending_ = false;
  bool keyConditionActive_ = false;
  std::function<void()> keyIrqCallback_{};
  std::function<void()> gameCardReadCallback_{};
  uint8_t sharedWramControl_ = 0;
  uint8_t vramStatus_ = 0;

  AccessObserver accessObserver_{};
  std::array<uint32_t, 2> lastAccessEnd_{};
  std::array<uint8_t, 2> lastAccessRegion_{};
  std::array<bool, 2> lastAccessValid_{};
  IoRead ioRead_{};
  unsigned accessWaitCycles(Cpu cpu, uint32_t address, unsigned width, bool write);
  IoWrite ioWrite_{};
  uint8_t readMapped8(Cpu cpu, uint32_t address) const;
  void writeMapped8(Cpu cpu, uint32_t address, uint8_t value);
  void updateKeyCondition();
  bool mapLcdcVram(uint32_t address, unsigned& bank, std::size_t& offset) const;
  bool mapCpuVram(Cpu cpu, uint32_t address, unsigned& bank,
                  std::size_t& offset) const;
  bool mapTextureVram(unsigned slot, unsigned& bank, std::size_t& base) const;
  bool mapTexturePalette(unsigned slot, unsigned& bank,
                         std::size_t& base) const;
};

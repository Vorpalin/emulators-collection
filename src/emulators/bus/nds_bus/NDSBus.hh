#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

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
  static constexpr std::size_t kIoSize = 4u * 1024u;

  NDSBus();

  void reset();
  uint8_t sharedWramControl() const { return sharedWramControl_; }
  void setSharedWramControl(uint8_t value) { sharedWramControl_ = value & 0x3u; }

  uint8_t read8(Cpu cpu, uint32_t address) const;
  uint16_t read16(Cpu cpu, uint32_t address) const;
  uint32_t read32(Cpu cpu, uint32_t address) const;
  void write8(Cpu cpu, uint32_t address, uint8_t value);
  void write16(Cpu cpu, uint32_t address, uint16_t value);
  void write32(Cpu cpu, uint32_t address, uint32_t value);

 private:
  std::array<uint8_t, kMainRamSize> mainRam_{};
  std::array<uint8_t, kSharedWramSize> sharedWram_{};
  std::array<uint8_t, kArm7WramSize> arm7Wram_{};
  std::array<uint8_t, kIoSize> io_{};
  uint8_t sharedWramControl_ = 0;

  uint8_t readMapped8(Cpu cpu, uint32_t address) const;
  void writeMapped8(Cpu cpu, uint32_t address, uint8_t value);
};

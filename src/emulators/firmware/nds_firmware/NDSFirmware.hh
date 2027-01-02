#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

/**
 * @brief Nintendo DS firmware flash, read by the ARM7 over SPI.
 *
 * No Nintendo code is included: the image is generated and only holds the
 * user settings games expect. The chip is read-only.
 */
class NDSFirmware {
 public:
  static constexpr std::size_t kSize = 0x40000u;  ///< 256 KiB.
  static constexpr std::size_t kUserSettings = 0x3FE00u;
  static constexpr std::size_t kUserSettingsSize = 0x100u;

  NDSFirmware();

  /**
   * @brief Exchanges one byte with the chip.
   * @param value Byte sent by the CPU.
   * @param hold Whether chip select stays asserted after this byte.
   * @return Byte sent back by the chip.
   */
  uint8_t transfer(uint8_t value, bool hold);
  void deselect();
  const std::vector<uint8_t>& image() const { return image_; }

 private:
  uint8_t exchange(uint8_t value);

  std::vector<uint8_t> image_;
  std::size_t count_ = 0;  ///< Bytes received since chip select.
  uint32_t address_ = 0;
  uint8_t command_ = 0;
};

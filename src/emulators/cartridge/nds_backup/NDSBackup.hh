#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

/**
 * @brief Cartridge backup memory behind the slot-1 SPI bus
 *        (AUXSPICNT 040001A0h, AUXSPIDATA 040001A2h).
 *
 * Supports 512 B, 8 KiB and 64 KiB EEPROM and 256 KiB to 1 MiB FLASH.
 * Transfers and programming complete immediately, so the busy flags always
 * read as zero. The ROM header does not describe the chip: a 64 KiB EEPROM is
 * assumed until setSize() or load() selects another size.
 */
class NDSBackup {
 public:
  static constexpr uint32_t kControlAddress = 0x040001A0u;
  static constexpr uint32_t kDataAddress = 0x040001A2u;
  static constexpr std::size_t kDefaultSize = 64u * 1024u;

  NDSBackup() { erase(); }

  /// Replace the chip with a blank one. Returns false for unknown sizes.
  bool setSize(std::size_t size);
  /// Blank the chip, keeping its size (a new cartridge was inserted).
  void erase();
  /// Reset the serial interface. Stored data survives, as on hardware.
  void reset();

  /// Restore a raw .sav image; its length selects the chip size.
  bool load(const uint8_t* data, std::size_t size);
  const std::vector<uint8_t>& data() const { return data_; }
  bool consumeDirty();

  /// Byte access to the three SPI register bytes at 040001A0h-040001A2h.
  uint8_t read8(uint32_t address) const;
  void write8(uint32_t address, uint8_t value);

 private:
  std::size_t size_ = kDefaultSize;
  std::vector<uint8_t> data_;
  bool dirty_ = false;

  uint16_t control_ = 0;
  uint8_t response_ = 0;

  // State of the command in progress, cleared when chip select is released.
  uint8_t command_ = 0;
  std::size_t count_ = 0;
  uint32_t address_ = 0;
  bool writeEnabled_ = false;

  bool isFlash() const { return size_ >= 256u * 1024u; }
  unsigned addressBytes() const;
  std::size_t pageSize() const;

  uint8_t transfer(uint8_t value);
  uint8_t dataByte(uint8_t value);
  void store(uint8_t value);
  void erasePage(std::size_t length);
  void release();
};

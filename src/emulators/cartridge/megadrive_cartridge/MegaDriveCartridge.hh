#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

/**
 * @file MegaDriveCartridge.hh
 * @brief Sega Mega Drive / Genesis cartridge: ROM, header, battery SRAM and
 *        the SSF2 bank mapper.
 */

/** @brief Serializable cartridge state (everything except the ROM data). */
struct MegaDriveCartridgeState {
  std::vector<uint8_t> sram;  ///< Battery RAM (compact, see sramSize()).
  uint8_t sramControl = 0;    ///< Register 0xA130F1: bit 0 map, bit 1 protect.
  std::array<uint8_t, 8> bank{{0, 1, 2, 3, 4, 5, 6, 7}};  ///< SSF2 pages.
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(MegaDriveCartridgeState, sram, sramControl,
                                   bank)

/** @brief Fields of the 256-byte header found at 0x100 of the ROM. */
struct MegaDriveHeader {
  std::string system;        ///< "SEGA MEGA DRIVE", "SEGA GENESIS"...
  std::string copyright;     ///< "(C)SEGA 1991.APR".
  std::string domesticName;  ///< Japanese title.
  std::string overseasName;  ///< International title.
  std::string serial;        ///< "GM 00001009-00".
  std::string regions;       ///< Region field ("JUE" or a hexadecimal digit).
  uint16_t checksum = 0;     ///< Checksum stored in the header.
  uint32_t romStart = 0, romEnd = 0;
  uint32_t ramStart = 0, ramEnd = 0;
  bool hasSram = false;  ///< "RA" backup marker present with a valid range.
  uint32_t sramStart = 0, sramEnd = 0;
};

/**
 * @class MegaDriveCartridge
 * @brief Everything seen at 0x000000-0x3FFFFF of the 68000 address space.
 *
 * Accepted images: raw `.bin` / `.md`, `.smd` files (512-byte copier header
 * with interleaved 16 KiB blocks, detected from the 0xAA 0xBB signature) and
 * raw dumps carrying a 512-byte copier header. ROMs are padded to a power of
 * two with 0xFF and mirrored, up to 8 MiB.
 *
 * **Battery RAM.** Declared by the header ("RA" at 0x1B0 and an address
 * range). Odd-only, even-only and 16-bit lanes are supported, stored without
 * the unused lane. With a ROM of 2 MiB or less it is always visible; larger
 * ROMs map it with bit 0 of register 0xA130F1 (bit 1 write-protects it).
 *
 * **SSF2 mapper.** ROMs over 4 MiB show the eight 512 KiB windows through
 * registers 0xA130F3-0xA130FF (slot 0 is fixed).
 */
class MegaDriveCartridge {
 public:
  enum class Region { Japan, USA, Europe };

  static constexpr std::size_t kMaxSize = 8u * 1024 * 1024;

  /**
   * @brief Loads a ROM image and resets the mapper.
   * @return false (see error()) if the image is empty, too small or too big.
   */
  bool load(const uint8_t *data, std::size_t size);
  bool loaded() const { return !rom_.empty(); }
  const std::string &error() const { return error_; }

  /** @brief Resets the mapper registers (battery RAM is kept). */
  void reset();

  /// @name 68000-side access (addresses below 0x400000)
  /// @{
  uint8_t readByte(uint32_t address) const;
  uint16_t readWord(uint32_t address) const;
  /** @brief Writes to the cartridge area (battery RAM only). */
  void writeByte(uint32_t address, uint8_t value);
  /** @brief Writes to the mapper registers 0xA130F1-0xA130FF. */
  void writeMapper(uint32_t address, uint8_t value);
  /// @}

  const MegaDriveHeader &header() const { return header_; }
  /** @brief Size in bytes of the ROM image before padding. */
  std::size_t romSize() const { return romSize_; }
  /** @brief Console region chosen from the header (USA, then Japan, Europe). */
  Region region() const;
  /** @brief True when the chosen region uses 50 Hz timing. */
  bool isPAL() const { return region() == Region::Europe; }
  /** @brief Sum of the 16-bit words from 0x200, as the header checksum. */
  uint16_t computeChecksum() const;

  /// @name Battery RAM
  /// @{
  bool hasBattery() const { return header_.hasSram; }
  const std::vector<uint8_t> &batteryRam() const { return state_.sram; }
  /** @brief Restores battery RAM; the size must match. */
  bool loadBatteryRam(const uint8_t *data, std::size_t size);
  /** @brief True if the game changed battery RAM since the last call. */
  bool consumeRamDirty() {
    const bool d = dirty_;
    dirty_ = false;
    return d;
  }
  /// @}

  const MegaDriveCartridgeState &getState() const { return state_; }
  void setState(const MegaDriveCartridgeState &s);

 private:
  enum class Lane { Both, Odd, Even };

  bool sramVisible(uint32_t address) const;
  std::size_t sramIndex(uint32_t address) const;
  bool sramLane(uint32_t address) const;
  uint8_t romByte(uint32_t address) const;

  std::vector<uint8_t> rom_;  ///< Padded to a power of two.
  std::size_t romSize_ = 0;
  bool banked_ = false;  ///< ROM over 4 MiB: SSF2 mapper active.
  MegaDriveHeader header_;
  Lane lane_ = Lane::Both;
  MegaDriveCartridgeState state_;
  std::string error_;
  bool dirty_ = false;
};

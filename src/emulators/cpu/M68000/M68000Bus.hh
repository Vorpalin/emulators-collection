#pragma once

#include <cstdint>

/**
 * @file M68000Bus.hh
 * @brief Bus interface required by the Motorola 68000 core.
 */

/**
 * @class M68000Bus
 * @brief 24-bit, big-endian bus seen by the 68000.
 *
 * The generic Bus interface only has 16-bit addresses, so the 68000 uses its
 * own. Addresses are already masked to 24 bits and word accesses are always
 * even (the CPU raises an address error before reaching the bus otherwise).
 */
class M68000Bus {
 public:
  virtual ~M68000Bus() = default;

  /** @brief Reads one byte. */
  virtual uint8_t readByte(uint32_t address) = 0;
  /** @brief Reads one big-endian word from an even address. */
  virtual uint16_t readWord(uint32_t address) = 0;
  /** @brief Writes one byte. */
  virtual void writeByte(uint32_t address, uint8_t value) = 0;
  /** @brief Writes one big-endian word to an even address. */
  virtual void writeWord(uint32_t address, uint16_t value) = 0;
};

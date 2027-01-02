#pragma once

#include <array>
#include <cstdint>

/**
 * @brief ARM9 hardware divider and square-root unit (04000280h-040002BFh).
 *
 * Results are computed when read, so the busy flags always read as zero;
 * hardware calculation latency is not modelled.
 */
class NDSMath {
 public:
  static constexpr uint32_t kBase = 0x04000280u;
  static constexpr uint32_t kSize = 0x40u;

  void reset() { io_.fill(0); }
  uint8_t read8(uint32_t address) const;
  void write8(uint32_t address, uint8_t value);

 private:
  std::array<uint8_t, kSize> io_{};

  uint64_t load(uint32_t offset, unsigned bytes) const;
};

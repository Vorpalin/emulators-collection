#include "emulators/math/nds_math/NDSMath.hh"

#include <limits>

namespace {

constexpr uint32_t kDivControl = 0x00u;
constexpr uint32_t kNumerator = 0x10u;
constexpr uint32_t kDenominator = 0x18u;
constexpr uint32_t kQuotient = 0x20u;
constexpr uint32_t kRemainder = 0x28u;
constexpr uint32_t kSqrtControl = 0x30u;
constexpr uint32_t kSqrtResult = 0x34u;
constexpr uint32_t kSqrtParameter = 0x38u;

int64_t signExtend32(uint64_t value) {
  return static_cast<int32_t>(static_cast<uint32_t>(value));
}

uint32_t integerSqrt(uint64_t value) {
  uint64_t result = 0;
  uint64_t bit = uint64_t{1} << 62u;
  while (bit > value) bit >>= 2u;
  while (bit != 0) {
    if (value >= result + bit) {
      value -= result + bit;
      result = (result >> 1u) + bit;
    } else {
      result >>= 1u;
    }
    bit >>= 2u;
  }
  return static_cast<uint32_t>(result);
}

}  // namespace

uint64_t NDSMath::load(uint32_t offset, unsigned bytes) const {
  uint64_t value = 0;
  for (unsigned i = 0; i < bytes; ++i)
    value |= uint64_t{io_[offset + i]} << (i * 8u);
  return value;
}

void NDSMath::write8(uint32_t address, uint8_t value) {
  const uint32_t offset = address - kBase;
  const bool writable = offset < 2u ||
                        (offset >= kNumerator && offset < kQuotient) ||
                        offset == kSqrtControl || offset >= kSqrtParameter;
  if (offset < kSize && writable) io_[offset] = value;
}

uint8_t NDSMath::read8(uint32_t address) const {
  const uint32_t offset = address - kBase;
  if (offset >= kSize) return 0;

  const unsigned mode = io_[kDivControl] & 3u;
  if (offset < kDivControl + 2u) {
    if (offset == 0u) return static_cast<uint8_t>(mode);
    // Bit 14 reports a zero 64-bit denominator, whatever the mode.
    return load(kDenominator, 8) == 0u ? 0x40u : 0u;
  }

  if (offset >= kQuotient && offset < kSqrtControl) {
    int64_t numerator = static_cast<int64_t>(load(kNumerator, 8));
    int64_t denominator = static_cast<int64_t>(load(kDenominator, 8));
    if (mode == 0u) numerator = signExtend32(load(kNumerator, 4));
    if (mode != 2u) denominator = signExtend32(load(kDenominator, 4));

    uint64_t quotient = 0;
    uint64_t remainder = 0;
    if (denominator == 0) {
      quotient = numerator < 0 ? 1u : ~uint64_t{0};
      remainder = static_cast<uint64_t>(numerator);
      // 32-bit mode inverts the upper half of the divide-by-zero quotient.
      if (mode == 0u) quotient ^= 0xFFFFFFFF00000000u;
    } else if (denominator == -1 &&
               numerator == std::numeric_limits<int64_t>::min()) {
      quotient = static_cast<uint64_t>(numerator);
    } else {
      quotient = static_cast<uint64_t>(numerator / denominator);
      remainder = static_cast<uint64_t>(numerator % denominator);
    }
    const uint64_t result = offset < kRemainder ? quotient : remainder;
    return static_cast<uint8_t>(result >> ((offset & 7u) * 8u));
  }

  if (offset >= kSqrtResult && offset < kSqrtParameter) {
    const unsigned bytes = (io_[kSqrtControl] & 1u) != 0u ? 8u : 4u;
    const uint32_t root = integerSqrt(load(kSqrtParameter, bytes));
    return static_cast<uint8_t>(root >> ((offset - kSqrtResult) * 8u));
  }
  if (offset == kSqrtControl) return io_[kSqrtControl] & 1u;
  return io_[offset];
}

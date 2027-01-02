#pragma once

#include <array>
#include <cstdint>
#include <functional>

/**
 * @brief Nintendo DS real-time clock, bit-banged by the ARM7 at 0x04000138.
 *
 * Command bytes arrive MSB first and data bytes LSB first. The date and time
 * always follow the host clock, so writes to them are ignored. Alarm
 * interrupts are not modelled.
 */
class NDSRTC {
 public:
  static constexpr uint32_t kAddress = 0x04000138u;

  struct DateTime {
    unsigned year = 0;  ///< Years since 2000.
    unsigned month = 1;
    unsigned day = 1;
    unsigned weekday = 0;
    unsigned hour = 0;  ///< 0-23.
    unsigned minute = 0;
    unsigned second = 0;
  };
  using Clock = std::function<DateTime()>;

  NDSRTC();

  /** Replaces the host clock; used by the tests. */
  void setClock(Clock clock) { clock_ = std::move(clock); }
  void reset();
  void write(uint8_t value);
  uint8_t read() const;

 private:
  static constexpr uint8_t kData = 1u << 0u;
  static constexpr uint8_t kSerialClock = 1u << 1u;
  static constexpr uint8_t kSelect = 1u << 2u;
  static constexpr uint8_t kDataOutput = 1u << 4u;
  static constexpr uint8_t k24Hour = 1u << 1u;

  void beginTransfer();
  void decodeCommand();
  void loadResponse();
  void storeByte(uint8_t value);

  Clock clock_;
  std::array<uint8_t, 7> buffer_{};
  std::array<std::array<uint8_t, 3>, 2> alarms_{};
  uint8_t port_ = 0;
  uint8_t shift_ = 0;
  uint8_t bits_ = 0;
  uint8_t index_ = 0;
  uint8_t command_ = 0;
  uint8_t status1_ = k24Hour;
  uint8_t status2_ = 0;
  uint8_t adjust_ = 0;
  uint8_t free_ = 0;
  bool haveCommand_ = false;
  bool reading_ = false;
  bool dataOut_ = false;
};

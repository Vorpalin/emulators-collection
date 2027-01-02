#include "emulators/rtc/nds_rtc/NDSRTC.hh"

#include <ctime>
#include <utility>

namespace {

uint8_t toBcd(unsigned value) {
  return static_cast<uint8_t>(((value / 10u) % 10u) << 4u | (value % 10u));
}

uint8_t reverseBits(uint8_t value) {
  uint8_t result = 0;
  for (unsigned i = 0; i < 8u; ++i)
    result = static_cast<uint8_t>(result << 1u | ((value >> i) & 1u));
  return result;
}

NDSRTC::DateTime hostTime() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  if (localtime_r(&now, &local) == nullptr) return {};
  return {static_cast<unsigned>(local.tm_year % 100),
          static_cast<unsigned>(local.tm_mon + 1),
          static_cast<unsigned>(local.tm_mday),
          static_cast<unsigned>(local.tm_wday),
          static_cast<unsigned>(local.tm_hour),
          static_cast<unsigned>(local.tm_min),
          static_cast<unsigned>(local.tm_sec)};
}

}  // namespace

NDSRTC::NDSRTC() : clock_(hostTime) {}

void NDSRTC::reset() {
  buffer_ = {};
  alarms_ = {};
  port_ = 0;
  status1_ = k24Hour;
  status2_ = 0;
  adjust_ = 0;
  free_ = 0;
  dataOut_ = false;
  beginTransfer();
}

void NDSRTC::beginTransfer() {
  shift_ = 0;
  bits_ = 0;
  index_ = 0;
  haveCommand_ = false;
  reading_ = false;
}

uint8_t NDSRTC::read() const {
  if ((port_ & kDataOutput) != 0u) return port_;
  return static_cast<uint8_t>((port_ & ~kData) | (dataOut_ ? kData : 0u));
}

void NDSRTC::write(uint8_t value) {
  const uint8_t previous = std::exchange(port_, value);
  if ((value & kSelect) == 0u) return;
  if ((previous & kSelect) == 0u) {
    beginTransfer();
    return;
  }

  const bool wasHigh = (previous & kSerialClock) != 0u;
  const bool isHigh = (value & kSerialClock) != 0u;
  if (wasHigh == isHigh) return;

  if (!isHigh) {
    // Falling edge: present the next bit of a read.
    if (reading_ && index_ < buffer_.size())
      dataOut_ = ((buffer_[index_] >> bits_) & 1u) != 0u;
    return;
  }

  // Rising edge: the current bit has been transferred.
  if (reading_) {
    if (++bits_ == 8u) {
      bits_ = 0;
      if (index_ < buffer_.size()) ++index_;
    }
    return;
  }
  if ((value & kDataOutput) == 0u) return;

  const uint8_t bit = value & kData;
  if (!haveCommand_)
    shift_ = static_cast<uint8_t>(shift_ << 1u | bit);
  else
    shift_ = static_cast<uint8_t>(shift_ | bit << bits_);
  if (++bits_ < 8u) return;

  if (haveCommand_)
    storeByte(shift_);
  else
    decodeCommand();
  shift_ = 0;
  bits_ = 0;
}

void NDSRTC::decodeCommand() {
  uint8_t byte = shift_;
  // The fixed 0110 code tells which bit order the caller used.
  if ((byte & 0xF0u) != 0x60u) byte = reverseBits(byte);
  if ((byte & 0xF0u) != 0x60u) return;
  command_ = (byte >> 1u) & 7u;
  reading_ = (byte & 1u) != 0u;
  haveCommand_ = true;
  if (reading_) loadResponse();
}

void NDSRTC::loadResponse() {
  buffer_ = {};
  switch (command_) {
    case 0:
      buffer_[0] = status1_;
      break;
    case 1:
      buffer_[0] = status2_;
      break;
    case 2:
    case 3: {
      const DateTime now = clock_();
      const bool fullDay = (status1_ & k24Hour) != 0u;
      const uint8_t hour =
          static_cast<uint8_t>(toBcd(fullDay ? now.hour : now.hour % 12u) |
                               (now.hour >= 12u ? 0x40u : 0u));
      if (command_ == 2u)
        buffer_ = {toBcd(now.year),
                   toBcd(now.month),
                   toBcd(now.day),
                   toBcd(now.weekday),
                   hour,
                   toBcd(now.minute),
                   toBcd(now.second)};
      else
        buffer_ = {hour, toBcd(now.minute), toBcd(now.second)};
      break;
    }
    case 4:
    case 5:
      for (unsigned i = 0; i < 3u; ++i) buffer_[i] = alarms_[command_ - 4u][i];
      break;
    case 6:
      buffer_[0] = adjust_;
      break;
    default:
      buffer_[0] = free_;
      break;
  }
}

void NDSRTC::storeByte(uint8_t value) {
  switch (command_) {
    case 0:
      if (index_ == 0u) {
        // Bit 0 resets the chip; only bits 1-3 are read/write.
        if ((value & 1u) != 0u) {
          status1_ = 0;
          status2_ = 0;
        } else {
          status1_ = value & 0x0Eu;
        }
      }
      break;
    case 1:
      if (index_ == 0u) status2_ = value;
      break;
    case 4:
    case 5:
      if (index_ < 3u) alarms_[command_ - 4u][index_] = value;
      break;
    case 6:
      if (index_ == 0u) adjust_ = value;
      break;
    case 7:
      if (index_ == 0u) free_ = value;
      break;
    default:
      break;  // Date and time follow the host clock.
  }
  if (index_ < buffer_.size()) ++index_;
}

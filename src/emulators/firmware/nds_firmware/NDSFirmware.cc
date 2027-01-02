#include "emulators/firmware/nds_firmware/NDSFirmware.hh"

#include <array>
#include <string_view>

namespace {

constexpr uint8_t kRead = 0x03u;
constexpr uint8_t kReadStatus = 0x05u;
constexpr uint8_t kFastRead = 0x0Bu;
constexpr uint8_t kReadId = 0x9Fu;

void put16(std::vector<uint8_t>& image, std::size_t at, unsigned value) {
  image[at] = static_cast<uint8_t>(value);
  image[at + 1u] = static_cast<uint8_t>(value >> 8u);
}

uint16_t crc16(const uint8_t* data, std::size_t size) {
  uint16_t crc = 0xFFFFu;
  for (std::size_t i = 0; i < size; ++i) {
    crc = static_cast<uint16_t>(crc ^ data[i]);
    for (unsigned bit = 0; bit < 8u; ++bit)
      crc = static_cast<uint16_t>((crc >> 1u) ^ ((crc & 1u) ? 0xA001u : 0u));
  }
  return crc;
}

void writeUserSettings(std::vector<uint8_t>& image, std::size_t base,
                       unsigned counter) {
  constexpr std::string_view kNickname = "PortalByte";
  put16(image, base, 5u);    // Format version.
  image[base + 0x03u] = 1u;  // Birthday: January 1st.
  image[base + 0x04u] = 1u;
  for (std::size_t i = 0; i < kNickname.size(); ++i)
    put16(image, base + 0x06u + 2u * i, static_cast<unsigned>(kNickname[i]));
  put16(image, base + 0x1Au, static_cast<unsigned>(kNickname.size()));
  // Touch calibration: the emulated ADC returns pixel * 16.
  put16(image, base + 0x58u, 32u * 16u);
  put16(image, base + 0x5Au, 32u * 16u);
  image[base + 0x5Cu] = 32u;
  image[base + 0x5Du] = 32u;
  put16(image, base + 0x5Eu, 224u * 16u);
  put16(image, base + 0x60u, 160u * 16u);
  image[base + 0x62u] = 224u;
  image[base + 0x63u] = 160u;
  put16(image, base + 0x64u, 1u);  // Language: English.
  put16(image, base + 0x70u, counter);
  put16(image, base + 0x72u, crc16(image.data() + base, 0x70u));
}

}  // namespace

NDSFirmware::NDSFirmware() : image_(kSize, 0u) {
  put16(image_, 0x20u, kUserSettings / 8u);
  // The two copies differ only by their update counter.
  writeUserSettings(image_, kUserSettings, 0u);
  writeUserSettings(image_, kUserSettings + kUserSettingsSize, 1u);
}

void NDSFirmware::deselect() {
  count_ = 0;
  address_ = 0;
  command_ = 0;
}

uint8_t NDSFirmware::transfer(uint8_t value, bool hold) {
  const uint8_t reply = exchange(value);
  if (!hold) deselect();
  return reply;
}

uint8_t NDSFirmware::exchange(uint8_t value) {
  const std::size_t position = count_++;
  if (position == 0u) {
    command_ = value;
    return 0u;
  }
  if (command_ == kReadStatus) return 0u;  // Never busy.
  if (command_ == kReadId) {
    constexpr std::array<uint8_t, 3> kId{0x20u, 0x40u, 0x12u};
    return position <= kId.size() ? kId[position - 1u] : 0u;
  }
  if (command_ != kRead && command_ != kFastRead) return 0u;
  if (position <= 3u) {
    address_ = (address_ << 8u) | value;
    return 0u;
  }
  if (command_ == kFastRead && position == 4u) return 0u;  // Dummy byte.
  return image_[address_++ % kSize];
}

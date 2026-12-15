#include "emulators/cartridge/megadrive_cartridge/MegaDriveCartridge.hh"

#include <algorithm>
#include <cstring>

namespace {

std::string field(const std::vector<uint8_t> &img, std::size_t off,
                  std::size_t len) {
  std::string s;
  for (std::size_t i = 0; i < len && off + i < img.size(); ++i) {
    const char c = static_cast<char>(img[off + i]);
    s.push_back(c >= 0x20 && c < 0x7F ? c : ' ');
  }
  const auto last = s.find_last_not_of(' ');
  return last == std::string::npos ? std::string() : s.substr(0, last + 1);
}

uint32_t be32(const std::vector<uint8_t> &img, std::size_t off) {
  return (static_cast<uint32_t>(img[off]) << 24) |
         (static_cast<uint32_t>(img[off + 1]) << 16) |
         (static_cast<uint32_t>(img[off + 2]) << 8) | img[off + 3];
}

bool hasSegaAt(const std::vector<uint8_t> &img, std::size_t off) {
  return img.size() >= off + 4 && std::memcmp(&img[off], "SEGA", 4) == 0;
}

}  // namespace

bool MegaDriveCartridge::load(const uint8_t *data, std::size_t size) {
  rom_.clear();
  error_.clear();
  header_ = MegaDriveHeader{};
  state_ = MegaDriveCartridgeState{};
  dirty_ = false;
  if (data == nullptr || size < 0x200) {
    error_ = "ROM too small";
    return false;
  }
  std::vector<uint8_t> img(data, data + size);
  if (img.size() % 0x4000 == 0x200 && img[8] == 0xAA && img[9] == 0xBB) {
    // SMD: 16 KiB blocks, first half = odd bytes, second half = even bytes.
    const std::size_t blocks = (img.size() - 0x200) / 0x4000;
    std::vector<uint8_t> out(blocks * 0x4000);
    for (std::size_t b = 0; b < blocks; ++b) {
      const std::size_t in = 0x200 + b * 0x4000;
      const std::size_t dst = b * 0x4000;
      for (std::size_t i = 0; i < 0x2000; ++i) {
        out[dst + 2 * i + 1] = img[in + i];
        out[dst + 2 * i] = img[in + 0x2000 + i];
      }
    }
    img = std::move(out);
  } else if (!hasSegaAt(img, 0x100) && hasSegaAt(img, 0x300)) {
    img.erase(img.begin(), img.begin() + 0x200);
  }
  if (img.size() < 0x200) {
    error_ = "ROM too small";
    return false;
  }
  if (img.size() > kMaxSize) {
    error_ = "ROM too large (> 8 MiB)";
    return false;
  }
  romSize_ = img.size();
  banked_ = romSize_ > 0x400000;

  header_.system = field(img, 0x100, 16);
  header_.copyright = field(img, 0x110, 16);
  header_.domesticName = field(img, 0x120, 48);
  header_.overseasName = field(img, 0x150, 48);
  header_.serial = field(img, 0x180, 14);
  header_.checksum = static_cast<uint16_t>((img[0x18E] << 8) | img[0x18F]);
  header_.romStart = be32(img, 0x1A0);
  header_.romEnd = be32(img, 0x1A4);
  header_.ramStart = be32(img, 0x1A8);
  header_.ramEnd = be32(img, 0x1AC);
  header_.regions = field(img, 0x1F0, 3);

  if (img[0x1B0] == 'R' && img[0x1B1] == 'A') {
    const uint32_t start = be32(img, 0x1B4), end = be32(img, 0x1B8);
    if (start <= end && end < 0x400000 && end - start < 0x100000) {
      header_.hasSram = true;
      header_.sramStart = start;
      header_.sramEnd = end;
      lane_ = (start & 1U) != 0 ? Lane::Odd
                                : ((end & 1U) != 0 ? Lane::Both : Lane::Even);
      const std::size_t span = end - start;
      state_.sram.assign(lane_ == Lane::Both ? span + 1 : span / 2 + 1, 0xFF);
    }
  }

  std::size_t padded = 1;
  while (padded < img.size()) padded <<= 1;
  img.resize(padded, 0xFF);
  rom_ = std::move(img);
  return true;
}

void MegaDriveCartridge::reset() {
  state_.sramControl = 0;
  state_.bank = {0, 1, 2, 3, 4, 5, 6, 7};
}

uint8_t MegaDriveCartridge::romByte(uint32_t address) const {
  uint32_t off = address;
  if (banked_) {
    off = (static_cast<uint32_t>(state_.bank[(address >> 19) & 7]) << 19) |
          (address & 0x7FFFF);
  }
  return rom_[off & (rom_.size() - 1)];
}

bool MegaDriveCartridge::sramVisible(uint32_t a) const {
  return header_.hasSram && a >= header_.sramStart && a <= header_.sramEnd &&
         (romSize_ <= 0x200000 || (state_.sramControl & 1) != 0);
}

bool MegaDriveCartridge::sramLane(uint32_t a) const {
  switch (lane_) {
    case Lane::Odd:
      return (a & 1U) != 0;
    case Lane::Even:
      return (a & 1U) == 0;
    default:
      return true;
  }
}

std::size_t MegaDriveCartridge::sramIndex(uint32_t a) const {
  const std::size_t off = a - header_.sramStart;
  return lane_ == Lane::Both ? off : off >> 1;
}

uint8_t MegaDriveCartridge::readByte(uint32_t address) const {
  if (rom_.empty()) return 0xFF;
  address &= 0x3FFFFF;
  if (sramVisible(address)) {
    if (!sramLane(address)) return 0xFF;
    const std::size_t i = sramIndex(address);
    return i < state_.sram.size() ? state_.sram[i] : 0xFF;
  }
  return romByte(address);
}

uint16_t MegaDriveCartridge::readWord(uint32_t address) const {
  return static_cast<uint16_t>((readByte(address) << 8) |
                               readByte(address + 1));
}

void MegaDriveCartridge::writeByte(uint32_t address, uint8_t value) {
  address &= 0x3FFFFF;
  if (!sramVisible(address) || (state_.sramControl & 2) != 0) return;
  if (!sramLane(address)) return;
  const std::size_t i = sramIndex(address);
  if (i < state_.sram.size() && state_.sram[i] != value) {
    state_.sram[i] = value;
    dirty_ = true;
  }
}

void MegaDriveCartridge::writeMapper(uint32_t address, uint8_t value) {
  const uint32_t reg = address & 0xFF;
  if (reg == 0xF1) {
    state_.sramControl = value & 3;
  } else if (banked_ && reg >= 0xF3 && (reg & 1U) != 0) {
    state_.bank[(reg - 0xF1) / 2] = value & 0x0F;
  }
}

MegaDriveCartridge::Region MegaDriveCartridge::region() const {
  const std::string &r = header_.regions;
  bool jp = false, us = false, eu = false;
  bool letters = false;
  for (const char c : r) {
    if (c == 'J') jp = letters = true;
    if (c == 'U') us = letters = true;
    if (c == 'E') eu = letters = true;
  }
  if (!letters && !r.empty()) {
    const char c = r[0];
    int v = -1;
    if (c >= '0' && c <= '9') v = c - '0';
    if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
    if (v >= 0) {
      jp = (v & 3) != 0;
      us = (v & 4) != 0;
      eu = (v & 8) != 0;
    }
  }
  if (us) return Region::USA;
  if (jp) return Region::Japan;
  if (eu) return Region::Europe;
  return Region::USA;
}

uint16_t MegaDriveCartridge::computeChecksum() const {
  uint32_t sum = 0;
  for (std::size_t a = 0x200; a + 1 < romSize_; a += 2) {
    sum += static_cast<uint32_t>((rom_[a] << 8) | rom_[a + 1]);
  }
  return static_cast<uint16_t>(sum);
}

bool MegaDriveCartridge::loadBatteryRam(const uint8_t *data, std::size_t size) {
  if (!header_.hasSram || data == nullptr || size != state_.sram.size()) {
    return false;
  }
  std::copy(data, data + size, state_.sram.begin());
  dirty_ = false;
  return true;
}

void MegaDriveCartridge::setState(const MegaDriveCartridgeState &s) {
  state_.sramControl = s.sramControl & 3;
  state_.bank = s.bank;
  for (auto &b : state_.bank) b &= 0x0F;
  if (s.sram.size() == state_.sram.size()) state_.sram = s.sram;
}

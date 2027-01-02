#include "emulators/cartridge/nds_backup/NDSBackup.hh"

#include <algorithm>

namespace {

constexpr uint16_t kHoldChipSelect = 1u << 6u;
constexpr uint16_t kSerialMode = 1u << 13u;
constexpr uint16_t kSlotEnable = 1u << 15u;
constexpr uint16_t kControlMask = 0xE043u;

constexpr uint8_t kWriteStatus = 0x01u;
constexpr uint8_t kPageProgram = 0x02u;  // EEPROM write
constexpr uint8_t kRead = 0x03u;
constexpr uint8_t kWriteDisable = 0x04u;
constexpr uint8_t kReadStatus = 0x05u;
constexpr uint8_t kWriteEnable = 0x06u;
constexpr uint8_t kPageWrite = 0x0Au;  // EEPROM 512 B: write upper half
constexpr uint8_t kReadUpper = 0x0Bu;  // FLASH: fast read
constexpr uint8_t kReadId = 0x9Fu;
constexpr uint8_t kSectorErase = 0xD8u;
constexpr uint8_t kPageErase = 0xDBu;

}  // namespace

bool NDSBackup::setSize(std::size_t size) {
  switch (size) {
    case 512u:
    case 8u * 1024u:
    case 64u * 1024u:
    case 256u * 1024u:
    case 512u * 1024u:
    case 1024u * 1024u:
      break;
    default:
      return false;
  }
  size_ = size;
  erase();
  return true;
}

void NDSBackup::erase() {
  data_.assign(size_, 0xFFu);
  dirty_ = false;
  reset();
}

void NDSBackup::reset() {
  control_ = 0;
  response_ = 0;
  writeEnabled_ = false;
  release();
}

bool NDSBackup::load(const uint8_t* data, std::size_t size) {
  if (data == nullptr || !setSize(size)) return false;
  data_.assign(data, data + size);
  return true;
}

bool NDSBackup::consumeDirty() {
  const bool dirty = dirty_;
  dirty_ = false;
  return dirty;
}

uint8_t NDSBackup::read8(uint32_t address) const {
  switch (address - kControlAddress) {
    case 0u:
      return static_cast<uint8_t>(control_);
    case 1u:
      return static_cast<uint8_t>(control_ >> 8u);
    case 2u:
      return response_;
    default:
      return 0;
  }
}

void NDSBackup::write8(uint32_t address, uint8_t value) {
  const uint32_t offset = address - kControlAddress;
  if (offset < 2u) {
    const unsigned shift = offset * 8u;
    const uint32_t merged =
        (control_ & ~(0xFFu << shift)) | (uint32_t{value} << shift);
    control_ = static_cast<uint16_t>(merged & kControlMask);
    // Disabling the slot or leaving serial mode releases the chip.
    if ((control_ & (kSlotEnable | kSerialMode)) != (kSlotEnable | kSerialMode))
      release();
  } else if (offset == 2u) {
    if ((control_ & (kSlotEnable | kSerialMode)) != (kSlotEnable | kSerialMode))
      return;
    response_ = transfer(value);
    if ((control_ & kHoldChipSelect) == 0u) release();
  }
}

unsigned NDSBackup::addressBytes() const {
  if (size_ == 512u) return 1u;
  return isFlash() ? 3u : 2u;
}

std::size_t NDSBackup::pageSize() const {
  if (size_ == 512u) return 16u;
  if (size_ == 8u * 1024u) return 32u;
  return isFlash() ? 256u : 128u;
}

uint8_t NDSBackup::transfer(uint8_t value) {
  const std::size_t index = count_++;
  if (index == 0u) {
    command_ = value;
    address_ = 0;
    if (value == kWriteEnable) writeEnabled_ = true;
    if (value == kWriteDisable) writeEnabled_ = false;
    return 0xFFu;
  }

  if (command_ == kReadStatus) return writeEnabled_ ? 0x02u : 0x00u;

  if (command_ == kReadId && isFlash()) {
    // ST Microelectronics FLASH, capacity encoded as log2(size).
    const uint8_t capacity = size_ == 256u * 1024u   ? 0x12u
                             : size_ == 512u * 1024u ? 0x13u
                                                     : 0x14u;
    if (index == 1u) return 0x20u;
    if (index == 2u) return 0x40u;
    return index == 3u ? capacity : 0xFFu;
  }

  const bool addressed =
      command_ == kRead || command_ == kPageProgram ||
      (isFlash() && (command_ == kPageWrite || command_ == kReadUpper ||
                     command_ == kSectorErase || command_ == kPageErase)) ||
      (size_ == 512u && (command_ == kPageWrite || command_ == kReadUpper));
  if (!addressed) return 0xFFu;

  if (index <= addressBytes()) {
    address_ = (address_ << 8u) | value;
    // The 512 B chip carries address bit 8 in the command byte.
    if (size_ == 512u && (command_ == kPageWrite || command_ == kReadUpper))
      address_ |= 0x100u;
    return 0xFFu;
  }

  // FLASH fast read inserts one dummy byte after the address.
  if (isFlash() && command_ == kReadUpper && index == addressBytes() + 1u)
    return 0xFFu;
  return dataByte(value);
}

uint8_t NDSBackup::dataByte(uint8_t value) {
  const bool read = command_ == kRead || command_ == kReadUpper;
  if (read) return data_[address_++ % size_];
  if (writeEnabled_ && command_ != kSectorErase && command_ != kPageErase)
    store(value);
  return 0xFFu;
}

void NDSBackup::store(uint8_t value) {
  const std::size_t offset = address_ % size_;
  // FLASH page program can only clear bits; page write replaces the byte.
  data_[offset] = isFlash() && command_ == kPageProgram
                      ? static_cast<uint8_t>(data_[offset] & value)
                      : value;
  dirty_ = true;
  // Writes wrap inside the current page.
  const auto page = static_cast<uint32_t>(pageSize());
  address_ = (address_ & ~(page - 1u)) | ((address_ + 1u) & (page - 1u));
}

void NDSBackup::erasePage(std::size_t length) {
  const std::size_t start = (address_ % size_) / length * length;
  std::fill_n(data_.begin() + static_cast<std::ptrdiff_t>(start), length,
              uint8_t{0xFFu});
  dirty_ = true;
}

void NDSBackup::release() {
  const bool complete = count_ > addressBytes();
  const bool write = command_ == kPageProgram || command_ == kPageWrite;
  const bool erase = command_ == kSectorErase || command_ == kPageErase;
  if (isFlash() && writeEnabled_ && complete && erase)
    erasePage(command_ == kSectorErase ? 64u * 1024u : 256u);
  // The write-enable latch drops once a write, erase or status write ends.
  if (count_ > 1u && (write || erase || command_ == kWriteStatus))
    writeEnabled_ = false;
  command_ = 0;
  count_ = 0;
  address_ = 0;
}

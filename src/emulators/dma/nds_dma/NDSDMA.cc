#include "emulators/dma/nds_dma/NDSDMA.hh"

#include <cassert>

namespace {
constexpr uint16_t kEnable = 1u << 15u;
constexpr uint16_t kIrqEnable = 1u << 14u;
constexpr uint16_t kRepeat = 1u << 9u;
constexpr uint16_t kWordTransfer = 1u << 10u;
constexpr uint16_t kArm7TimingMask = 0x3000u;
constexpr uint16_t kArm9TimingMask = 0x3800u;
constexpr uint16_t kSourceModeMask = 0x0180u;
constexpr uint16_t kDestinationModeMask = 0x0060u;
}

NDSDMA::NDSDMA(NDSInterruptController& interrupts, Cpu cpu)
    : interrupts_(interrupts), cpu_(cpu) {
  reset();
}

void NDSDMA::reset() { channels_ = {}; }

uint32_t NDSDMA::countMask(unsigned channel) const {
  assert(channel < kChannelCount);
  if (cpu_ == Cpu::Arm9)
    return channel == 3u ? 0xFFFFu : 0x1FFFFFu;
  return channel == 3u ? 0xFFFFu : 0x3FFFu;
}

uint8_t NDSDMA::startTiming(uint16_t control) const {
  const uint16_t timingMask = cpu_ == Cpu::Arm9 ? kArm9TimingMask : kArm7TimingMask;
  const unsigned shift = cpu_ == Cpu::Arm9 ? 11u : 12u;
  return static_cast<uint8_t>((control & timingMask) >> shift);
}

bool NDSDMA::wordTransfer(uint16_t control) const {
  return (control & kWordTransfer) != 0u;
}

bool NDSDMA::repeat(uint16_t control) const {
  return (control & kRepeat) != 0u;
}

uint8_t NDSDMA::sourceMode(uint16_t control) const {
  return static_cast<uint8_t>((control & kSourceModeMask) >> 7u);
}

uint8_t NDSDMA::destinationMode(uint16_t control) const {
  return static_cast<uint8_t>((control & kDestinationModeMask) >> 5u);
}

uint32_t NDSDMA::readSource(unsigned channel) const {
  assert(channel < kChannelCount);
  return channels_[channel].source;
}

uint32_t NDSDMA::readDestination(unsigned channel) const {
  assert(channel < kChannelCount);
  return channels_[channel].destination;
}

uint16_t NDSDMA::readCount(unsigned channel) const {
  assert(channel < kChannelCount);
  return channels_[channel].count;
}

uint16_t NDSDMA::readControl(unsigned channel) const {
  assert(channel < kChannelCount);
  return channels_[channel].control;
}

uint32_t NDSDMA::readRegister(uint32_t address) const {
  if (address < kDmaBase || address >= kDmaBase + 0x30u)
    return 0xFFFFFFFFu;

  const uint32_t offset = address - kDmaBase;
  const unsigned channel = offset / 12u;
  const unsigned reg = offset % 12u;
  const auto& item = channels_[channel];
  switch (reg) {
    case 0u:
      return item.source;
    case 4u:
      return item.destination;
    case 8u:
      return item.count;
    case 10u:
      return item.control;
    default:
      return 0xFFFFFFFFu;
  }
}

void NDSDMA::writeRegister(uint32_t address, uint32_t value) {
  if (address < kDmaBase || address >= kDmaBase + 0x30u) return;

  const uint32_t offset = address - kDmaBase;
  const unsigned channel = offset / 12u;
  const unsigned reg = offset % 12u;
  auto& item = channels_[channel];

  switch (reg) {
    case 0u:
      item.source = value;
      break;
    case 4u:
      item.destination = value;
      item.initialDestination = value;
      break;
    case 8u:
      item.count = static_cast<uint16_t>(value & countMask(channel));
      break;
    case 10u: {
      const bool wasEnabled = (item.control & kEnable) != 0u;
      item.control = static_cast<uint16_t>(value & 0xFFE0u);
      const bool enabled = (item.control & kEnable) != 0u;
      if (!wasEnabled && enabled) {
        item.active = true;
        // Immediate DMA begins as soon as the enable bit is written.
        // The caller supplies bus callbacks on trigger(0).
      } else if (wasEnabled && !enabled) {
        item.active = false;
      }
      break;
    }
    default:
      break;
  }
}

uint32_t NDSDMA::transferCount(unsigned channel, const Channel& item) const {
  if (item.count != 0u) return item.count;
  if (cpu_ == Cpu::Arm9)
    return channel == 3u ? 0x10000u : 0x200000u;
  return channel == 3u ? 0x10000u : 0x4000u;
}

void NDSDMA::complete(unsigned channel, Channel& item) {
  if ((item.control & kIrqEnable) != 0u)
    interrupts_.request(cpu_, 1u << (8u + channel));
  if (repeat(item.control) && startTiming(item.control) != 0u) {
    if (destinationMode(item.control) == 3u)
      item.destination = item.initialDestination;
    item.pending = false;
    item.remaining = 0u;
  } else {
    item.control = static_cast<uint16_t>(item.control & ~kEnable);
    item.active = false;
    item.pending = false;
    item.remaining = 0u;
  }
}

void NDSDMA::trigger(uint8_t timing, const Read& read, const Write& write) {
  read_ = read;
  write_ = write;
  for (auto& item : channels_) {
    if (item.active && startTiming(item.control) == timing)
      item.pending = true;
  }
}

unsigned NDSDMA::service(unsigned transferBudget) {
  if (!read_ || !write_) return 0u;
  unsigned completed = 0u;
  while (completed < transferBudget) {
    bool found = false;
    for (unsigned channel = 0; channel < kChannelCount; ++channel) {
      auto& item = channels_[channel];
      if (!item.active || !item.pending) continue;
      if (item.remaining == 0u)
        item.remaining = transferCount(channel, item);
      const bool word = wordTransfer(item.control);
      const uint32_t width = word ? 4u : 2u;
      const uint8_t srcMode = sourceMode(item.control);
      const uint8_t dstMode = destinationMode(item.control);
      const uint32_t value = read_(item.source, word);
      write_(item.destination, value, word);
      if (srcMode == 0u || srcMode == 3u) item.source += width;
      else if (srcMode == 1u) item.source -= width;
      if (dstMode == 0u || dstMode == 3u) item.destination += width;
      else if (dstMode == 1u) item.destination -= width;
      --item.remaining;
      ++completed;
      if (item.remaining == 0u) complete(channel, item);
      found = true;
      break;  // Lowest-numbered enabled channel wins each bus grant.
    }
    if (!found) break;
  }
  return completed;
}

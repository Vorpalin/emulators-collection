#include "emulators/timer/nds_timer/NDSTimer.hh"

#include <cassert>

namespace {
constexpr uint16_t kEnable = 1u << 7u;
constexpr uint16_t kIrqEnable = 1u << 6u;
constexpr uint16_t kCascade = 1u << 2u;
constexpr uint32_t kTimerIrqBase = 3u;
}

NDSTimer::NDSTimer(NDSInterruptController& interrupts, Cpu cpu)
    : interrupts_(interrupts), cpu_(cpu) {
  reset();
}

void NDSTimer::reset() { channels_ = {}; }

uint32_t NDSTimer::prescaler(uint16_t control) {
  constexpr uint32_t divisors[] = {1u, 64u, 256u, 1024u};
  return divisors[control & 0x3u];
}

void NDSTimer::writeReload(unsigned timer, uint16_t value) {
  assert(timer < kTimerCount);
  auto& channel = channels_[timer];
  channel.reload = value;
  if ((channel.control & kEnable) == 0u) channel.counter = value;
}

void NDSTimer::writeControl(unsigned timer, uint16_t value) {
  assert(timer < kTimerCount);
  auto& channel = channels_[timer];
  const bool wasEnabled = (channel.control & kEnable) != 0u;
  channel.control = value & 0x00C7u;
  const bool isEnabled = (channel.control & kEnable) != 0u;
  if (!wasEnabled && isEnabled) {
    channel.counter = channel.reload;
    channel.prescalerPhase = 0;
  } else if (wasEnabled && !isEnabled) {
    channel.prescalerPhase = 0;
  }
}

uint16_t NDSTimer::readCounter(unsigned timer) const {
  assert(timer < kTimerCount);
  return channels_[timer].counter;
}

uint16_t NDSTimer::readControl(unsigned timer) const {
  assert(timer < kTimerCount);
  return channels_[timer].control;
}

uint16_t NDSTimer::readRegister(uint32_t address) const {
  if (address < kTimerBase || address >= kTimerBase + 0x10u) return 0xFFFFu;
  const unsigned timer = (address - kTimerBase) / 4u;
  const bool control = ((address - kTimerBase) & 2u) != 0u;
  return control ? readControl(timer) : readCounter(timer);
}

void NDSTimer::writeRegister(uint32_t address, uint16_t value) {
  if (address < kTimerBase || address >= kTimerBase + 0x10u) return;
  const unsigned timer = (address - kTimerBase) / 4u;
  const bool control = ((address - kTimerBase) & 2u) != 0u;
  if (control)
    writeControl(timer, value);
  else
    writeReload(timer, value);
}

void NDSTimer::increment(unsigned timer) {
  auto& channel = channels_[timer];
  channel.counter = static_cast<uint16_t>(channel.counter + 1u);
  if (channel.counter == 0u) {
    channel.counter = channel.reload;
    if ((channel.control & kIrqEnable) != 0u)
      interrupts_.request(cpu_, 1u << (kTimerIrqBase + timer));
    incrementCascade(timer + 1u);
  }
}

void NDSTimer::incrementCascade(unsigned timer) {
  if (timer >= kTimerCount) return;
  auto& channel = channels_[timer];
  if ((channel.control & (kEnable | kCascade)) != (kEnable | kCascade))
    return;
  increment(timer);
}

void NDSTimer::tick(uint32_t cycles) {
  for (unsigned timer = 0; timer < kTimerCount; ++timer) {
    auto& channel = channels_[timer];
    if ((channel.control & kEnable) == 0u ||
        (timer != 0u && (channel.control & kCascade) != 0u))
      continue;

    const uint32_t divisor = prescaler(channel.control);
    const uint64_t accumulated =
        static_cast<uint64_t>(channel.prescalerPhase) + cycles;
    uint64_t ticks = accumulated / divisor;
    channel.prescalerPhase = static_cast<uint32_t>(accumulated % divisor);

    while (ticks-- != 0u) increment(timer);
  }
}

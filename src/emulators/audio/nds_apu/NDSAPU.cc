#include "emulators/audio/nds_apu/NDSAPU.hh"

#include "emulators/bus/nds_bus/NDSBus.hh"

#include <algorithm>
#include <limits>

namespace {
constexpr uint32_t kSoundChannelBase = 0x04000400u;
constexpr uint32_t kSoundChannelStride = 0x10u;

uint32_t channelRegister(const NDSBus& bus, unsigned channel,
                         uint32_t offset) {
  return bus.read32(NDSBus::Cpu::Arm7,
                    kSoundChannelBase + channel * kSoundChannelStride +
                        offset);
}

int16_t clampSample(int32_t value) {
  return static_cast<int16_t>(
      std::clamp(value, static_cast<int32_t>(
                            std::numeric_limits<int16_t>::min()),
                 static_cast<int32_t>(
                     std::numeric_limits<int16_t>::max())));
}
}  // namespace

void NDSAPU::reset() {
  channels_ = {};
  sampleClockRemainder_ = 0;
  cycleRemainder_ = 0;
}

void NDSAPU::startChannel(NDSBus& bus, unsigned channel) {
  auto& state = channels_[channel];
  const uint32_t base = kSoundChannelBase + channel * kSoundChannelStride;
  state.address = bus.read32(NDSBus::Cpu::Arm7, base) & 0x0FFFFFFFu;
  const uint32_t timerAndPoint =
      bus.read32(NDSBus::Cpu::Arm7, base + 4u);
  state.timer = static_cast<uint16_t>(timerAndPoint);
  state.timerCounter = state.timer;
  state.loopPoint = (timerAndPoint >> 16u) & 0xFFFFu;
  const uint32_t lengthAndControl =
      bus.read32(NDSBus::Cpu::Arm7, base + 8u);
  state.length = lengthAndControl & 0x003FFFFFu;
  const uint32_t control = channelRegister(bus, channel, 0xCu);
  state.volume = static_cast<uint8_t>(control & 0x7Fu);
  state.volumeShift = static_cast<uint8_t>((control >> 8u) & 3u);
  state.pan = static_cast<uint8_t>((control >> 16u) & 0x7Fu);
  state.format = static_cast<uint8_t>((control >> 29u) & 3u);
  state.position = 0;
  state.currentSample = 0;
  state.active = state.length != 0u && state.format <= 1u;
  // START is a write-one trigger and clears after the channel starts.
  bus.write32(NDSBus::Cpu::Arm7, base + 0xCu, control & ~(1u << 31u));
}

int16_t NDSAPU::readSample(const NDSBus& bus,
                           const ChannelState& channel) const {
  if (channel.format == 0u) {
    const uint32_t packed = bus.read32(
        NDSBus::Cpu::Arm7, channel.address + (channel.position & ~3u));
    const unsigned shift = (channel.position & 3u) * 8u;
    return static_cast<int16_t>(
        static_cast<int8_t>((packed >> shift) & 0xFFu) * 256);
  }
  const uint32_t packed = bus.read32(
      NDSBus::Cpu::Arm7, channel.address + (channel.position & ~3u));
  const unsigned shift = (channel.position & 2u) * 8u;
  return static_cast<int16_t>((packed >> shift) & 0xFFFFu);
}

void NDSAPU::advanceChannel(NDSBus& bus, unsigned channel,
                            uint32_t cycles) {
  auto& state = channels_[channel];
  if (!state.active) return;
  const uint32_t period = 0x10000u - state.timer;
  if (period == 0u) return;
  uint64_t elapsed = static_cast<uint64_t>(state.timerCounter) + cycles;
  uint64_t ticks = elapsed / period;
  const uint32_t remainder = static_cast<uint32_t>(elapsed % period);
  state.timerCounter = static_cast<uint16_t>(
      remainder == 0u ? 0u : period - remainder);
  if (state.timerCounter == 0u) state.timerCounter = state.timer;
  while (ticks-- != 0u && state.active) {
    state.currentSample = readSample(bus, state);
    state.position += state.format == 0u ? 1u : 2u;
    const uint32_t byteLength =
        state.length * (state.format == 0u ? 4u : 4u);
    const uint32_t loopOffset = state.loopPoint * 4u;
    if (state.position >= byteLength) {
      const uint32_t control = channelRegister(bus, channel, 0xCu);
      const unsigned repeat = (control >> 27u) & 3u;
      if (repeat == 1u && loopOffset < byteLength) {
        state.position = loopOffset;
      } else {
        state.active = false;
        state.currentSample = 0;
        uint32_t stopped = control & ~(1u << 31u);
        bus.write32(NDSBus::Cpu::Arm7,
                    kSoundChannelBase + channel * kSoundChannelStride + 0xCu,
                    stopped);
      }
    }
  }
}

void NDSAPU::mixFrame(std::vector<float>& output) const {
  int64_t left = 0;
  int64_t right = 0;
  for (const auto& channel : channels_) {
    if (!channel.active || channel.volume == 0u) continue;
    int32_t sample = channel.currentSample;
    sample = sample * channel.volume / 127;
    switch (channel.volumeShift) {
      case 1: sample /= 2; break;
      case 2: sample /= 4; break;
      case 3: sample /= 16; break;
      default: break;
    }
    left += static_cast<int64_t>(sample) * (127u - channel.pan) / 127;
    right += static_cast<int64_t>(sample) * channel.pan / 127;
  }
  constexpr float kNormalization = 1.0f / (32768.0f * 4.0f);
  output.push_back(std::clamp(static_cast<float>(left) * kNormalization,
                              -1.0f, 1.0f));
  output.push_back(std::clamp(static_cast<float>(right) * kNormalization,
                              -1.0f, 1.0f));
}

void NDSAPU::process(NDSBus& bus, uint64_t arm7Cycles, int sampleRate,
                     std::vector<float>& output) {
  if (sampleRate < 8000 || sampleRate > 192000 || arm7Cycles == 0u) return;
  for (unsigned channel = 0; channel < kChannelCount; ++channel) {
    const uint32_t control = channelRegister(bus, channel, 0xCu);
    if ((control & (1u << 31u)) != 0u) startChannel(bus, channel);
  }

  // Convert ARM7 clock cycles to host-rate stereo frames without long-term
  // drift. A fractional cycle accumulator distributes non-integral periods.
  const uint64_t total = sampleClockRemainder_ +
                         arm7Cycles * static_cast<uint64_t>(sampleRate);
  uint64_t frames = total / kArm7ClockHz;
  sampleClockRemainder_ = total % kArm7ClockHz;
  while (frames-- != 0u) {
    cycleRemainder_ += kArm7ClockHz;
    const uint32_t cyclesPerFrame =
        static_cast<uint32_t>(cycleRemainder_ /
                              static_cast<uint64_t>(sampleRate));
    cycleRemainder_ %= static_cast<uint64_t>(sampleRate);
    for (unsigned channel = 0; channel < kChannelCount; ++channel)
      advanceChannel(bus, channel, cyclesPerFrame);
    mixFrame(output);
  }
}

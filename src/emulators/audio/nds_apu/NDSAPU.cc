#include "emulators/audio/nds_apu/NDSAPU.hh"

#include "emulators/bus/nds_bus/NDSBus.hh"

#include <algorithm>

namespace {
constexpr uint32_t kSoundChannelBase = 0x04000400u;
constexpr uint32_t kSoundChannelStride = 0x10u;

uint32_t channelRegister(const NDSBus& bus, unsigned channel,
                         uint32_t offset) {
  return bus.read32(NDSBus::Cpu::Arm7,
                    kSoundChannelBase + channel * kSoundChannelStride +
                        offset);
}

constexpr std::array<int, 89> kAdpcmStepTable = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
constexpr std::array<int, 8> kAdpcmIndexTable = {-1,-1,-1,-1,2,4,6,8};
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
  state.timerCounter = 0x10000u - state.timer;
  state.loopPoint = (timerAndPoint >> 16u) & 0xFFFFu;
  const uint32_t lengthAndControl =
      bus.read32(NDSBus::Cpu::Arm7, base + 8u);
  state.length = lengthAndControl & 0x003FFFFFu;
  const uint32_t control = channelRegister(bus, channel, 0xCu);
  state.volume = static_cast<uint8_t>(control & 0x7Fu);
  state.volumeShift = static_cast<uint8_t>((control >> 8u) & 3u);
  state.pan = static_cast<uint8_t>((control >> 16u) & 0x7Fu);
  state.format = static_cast<uint8_t>((control >> 29u) & 3u);
  state.psgDuty = static_cast<uint8_t>((control >> 24u) & 7u);
  state.psgPhase = 0u;
  state.noiseLfsr = 0x7FFFu;
  state.position = 0;
  state.currentSample = 0;
  state.adpcmPredictor = 0;
  state.adpcmStepIndex = 0;
  state.adpcmHighNibble = false;
  state.stopPending = false;
  if (state.format == 2u && state.length > 1u) {
    const uint32_t header = bus.read32(NDSBus::Cpu::Arm7, state.address);
    state.adpcmPredictor = static_cast<int16_t>(header & 0xFFFFu);
    state.adpcmStepIndex = static_cast<uint8_t>(std::min<uint32_t>((header >> 16u) & 0x7Fu, 88u));
    state.position = 4u;
  }
  state.active = (state.format == 3u && channel >= 8u) ||
                 (state.length != 0u && state.format <= 2u &&
                  (state.format != 2u || state.length > 1u));
  // START is a write-one trigger and clears after the channel starts.
  bus.write32(NDSBus::Cpu::Arm7, base + 0xCu, control & ~(1u << 31u));
}

int16_t NDSAPU::decodeAdpcmNibble(ChannelState& channel, uint8_t nibble) const {
  const int step = kAdpcmStepTable[channel.adpcmStepIndex];
  int delta = step >> 3;
  if ((nibble & 1u) != 0u) delta += step >> 2;
  if ((nibble & 2u) != 0u) delta += step >> 1;
  if ((nibble & 4u) != 0u) delta += step;
  channel.adpcmPredictor += (nibble & 8u) != 0u ? -delta : delta;
  channel.adpcmPredictor = std::clamp(channel.adpcmPredictor, -32768, 32767);
  const int next = static_cast<int>(channel.adpcmStepIndex) + kAdpcmIndexTable[nibble & 7u];
  channel.adpcmStepIndex = static_cast<uint8_t>(std::clamp(next, 0, 88));
  return static_cast<int16_t>(channel.adpcmPredictor);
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
  uint64_t ticks = 0u;
  if (cycles >= state.timerCounter) {
    const uint32_t afterFirst = cycles - state.timerCounter;
    ticks = 1u + afterFirst / period;
    state.timerCounter = period - (afterFirst % period);
  } else {
    state.timerCounter -= cycles;
  }
  while (ticks-- != 0u && state.active) {
    // Keep the terminal sample for its complete timer interval. The channel
    // and START bit are cleared on the following sample tick.
    if (state.stopPending) {
      state.active = false;
      state.stopPending = false;
      state.currentSample = 0;
      const uint32_t control = channelRegister(bus, channel, 0xCu);
      bus.write32(NDSBus::Cpu::Arm7,
                  kSoundChannelBase + channel * kSoundChannelStride + 0xCu,
                  control & ~(1u << 31u));
      break;
    }
    if (state.format == 3u) {
      // Channels 8-13 generate programmable square waves; channels 14-15
      // use the DS 15-bit feedback noise generator instead of sample RAM.
      if (channel >= 14u) {
        const uint16_t feedback = static_cast<uint16_t>(
            (state.noiseLfsr ^ (state.noiseLfsr >> 1u)) & 1u);
        state.noiseLfsr = static_cast<uint16_t>(
            (state.noiseLfsr >> 1u) | (feedback << 14u));
        state.currentSample = (state.noiseLfsr & 1u) != 0u
                                  ? 32767 : -32768;
      } else {
        state.psgPhase = static_cast<uint8_t>((state.psgPhase + 1u) & 7u);
        state.currentSample = state.psgPhase <= state.psgDuty
                                  ? 32767 : -32768;
      }
    } else if (state.format == 2u) {
      const uint32_t packed = bus.read32(NDSBus::Cpu::Arm7, state.address + (state.position & ~3u));
      const uint8_t byte = static_cast<uint8_t>(packed >> ((state.position & 3u) * 8u));
      const uint8_t nibble = state.adpcmHighNibble ? static_cast<uint8_t>(byte >> 4u) : static_cast<uint8_t>(byte & 0x0Fu);
      state.currentSample = decodeAdpcmNibble(state, nibble);
      if (state.adpcmHighNibble) ++state.position;
      state.adpcmHighNibble = !state.adpcmHighNibble;
    } else {
      state.currentSample = readSample(bus, state);
      state.position += state.format == 0u ? 1u : 2u;
    }
    if (state.format == 3u) continue;
    const uint32_t byteLength = state.length * 4u;
    const uint32_t loopOffset = state.loopPoint * 4u;
    if (state.position >= byteLength) {
      const uint32_t control = channelRegister(bus, channel, 0xCu);
      const unsigned repeat = (control >> 27u) & 3u;
      if (repeat == 1u && loopOffset < byteLength && state.format != 2u) {
        state.position = loopOffset;
      } else {
        state.stopPending = true;
      }
    }
  }
}

void NDSAPU::mixFrame(NDSBus& bus, std::vector<float>& output) const {
  const uint16_t soundControl = bus.read16(NDSBus::Cpu::Arm7, 0x04000500u);
  if ((soundControl & 0x8000u) == 0u) {
    output.push_back(0.0f);
    output.push_back(0.0f);
    return;
  }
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
  const unsigned masterVolume = soundControl & 0x7Fu;
  const unsigned ratio = (soundControl >> 8u) & 3u;
  const float ratioScale = ratio == 0u ? 1.0f
                          : ratio == 1u ? 0.5f
                          : ratio == 2u ? 0.25f
                                        : 0.5f;
  const float normalization =
      (1.0f / (32768.0f * 4.0f)) *
      (static_cast<float>(masterVolume) / 127.0f) * ratioScale;
  output.push_back(std::clamp(static_cast<float>(left) * normalization,
                              -1.0f, 1.0f));
  output.push_back(std::clamp(static_cast<float>(right) * normalization,
                              -1.0f, 1.0f));
}

void NDSAPU::process(NDSBus& bus, uint64_t arm7Cycles, int sampleRate,
                     std::vector<float>& output) {
  if (sampleRate < 8000 || sampleRate > 192000 || arm7Cycles == 0u) return;
  for (unsigned channel = 0; channel < kChannelCount; ++channel) {
    const uint32_t control = channelRegister(bus, channel, 0xCu);
    if ((control & (1u << 31u)) != 0u) {
      startChannel(bus, channel);
    } else if (channels_[channel].active) {
      channels_[channel].volume = static_cast<uint8_t>(control & 0x7Fu);
      channels_[channel].volumeShift =
          static_cast<uint8_t>((control >> 8u) & 3u);
      channels_[channel].pan =
          static_cast<uint8_t>((control >> 16u) & 0x7Fu);
    }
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
    mixFrame(bus, output);
  }
}

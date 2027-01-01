#include "emulators/audio/gba_apu/GBAAPU.hh"

#include <algorithm>
#include <cmath>

namespace {
constexpr uint16_t kDmaBase = 0x00B0;
constexpr uint16_t kSoundCnt = 0x0084;
constexpr uint32_t kCpuHz = 16777216u;
constexpr uint16_t kDutyMasks[4] = {0x0001u, 0x0081u, 0x0087u, 0x007Eu};
uint16_t io16(GBABus& bus, uint16_t offset) { return bus.io16(offset); }
uint32_t io32(GBABus& bus, uint16_t offset) { return bus.io32(offset); }
uint8_t io8(GBABus& bus, uint16_t offset) {
  return bus.io()[offset];
}
uint32_t phaseIncrement(double frequency, int sampleRate) {
  constexpr double kPhaseRange = 4294967296.0;
  const double increment = std::fmod(
      std::max(1.0, frequency * kPhaseRange / sampleRate), kPhaseRange);
  return static_cast<uint32_t>(increment);
}
}  // namespace

void GBAAPU::reset() {
  state_ = {};
  state_.noiseLfsr = 0x7FFFu;
}

void GBAAPU::clockFifos(GBABus& bus, unsigned timer, uint32_t overflows,
                        const std::function<void(unsigned)>& dma) {
  const uint16_t soundControl = io16(bus, 0x0082u);
  for (unsigned fifo = 0; fifo < 2; ++fifo) {
    const unsigned selectedTimer = (soundControl >> (10u + 4u * fifo)) & 1u;
    if (selectedTimer != timer) continue;
    for (uint32_t tick = 0; tick < overflows; ++tick) {
      state_.currentSamples[fifo] = bus.popSoundFifo(fifo);
      if (bus.soundFifoLevel(fifo) <= 16u) {
        const uint32_t fifoAddress = fifo == 0u ? 0x040000A0u : 0x040000A4u;
        for (unsigned channel = 1; channel <= 2; ++channel) {
          const uint16_t base = static_cast<uint16_t>(kDmaBase + channel * 12u);
          const uint16_t control = io16(bus, static_cast<uint16_t>(base + 10u));
          if ((control & 0x8000u) && ((control >> 12u) & 3u) == 3u &&
              (io32(bus, static_cast<uint16_t>(base + 4u)) & ~3u) ==
                  fifoAddress)
            dma(channel);
        }
      }
    }
  }
}

void GBAAPU::triggerChannel(GBABus& bus, unsigned channel, uint16_t frequency) {
  auto& state = state_.channels[channel];
  state.frequency = frequency & 0x07FFu;
  const uint16_t envelope = io16(bus, channel == 0 ? 0x0062u :
                                     channel == 1 ? 0x0068u :
                                     channel == 2 ? 0x0072u : 0x0078u);
  if (channel < 2) {
    state.length = static_cast<uint16_t>(64u - (envelope & 0x3Fu));
    state.envelopeVolume = static_cast<uint8_t>((envelope >> 12u) & 15u);
    state.envelopeIncrease = (envelope & 0x0800u) != 0;
    state.envelopeTimer = static_cast<uint8_t>((envelope >> 8u) & 7u);
  } else if (channel == 2) {
    state.length = static_cast<uint16_t>(256u - (envelope & 0xFFu));
    state.envelopeVolume = 15u;
  } else {
    state.length = static_cast<uint16_t>(64u - (envelope & 0x3Fu));
    state.envelopeVolume = static_cast<uint8_t>((envelope >> 12u) & 15u);
    state.envelopeIncrease = (envelope & 0x0800u) != 0;
    state.envelopeTimer = static_cast<uint8_t>((envelope >> 8u) & 7u);
  }
  state.phase = 0;
  state.enabled = true;
  if (channel == 0) {
    const uint16_t sweep = io16(bus, 0x0060u);
    state.sweepShadow = static_cast<int16_t>(state.frequency);
    state.sweepTimer = static_cast<uint8_t>((sweep >> 4u) & 7u);
    state.sweepNegateUsed = false;
  } else if (channel == 3) {
    state_.noiseLfsr = 0x7FFFu;
    state_.noisePhase = 0;
  }
}

void GBAAPU::clockLength(GBABus& bus) {
  for (unsigned channel = 0; channel < 4; ++channel) {
    if (!state_.channels[channel].enabled) continue;
    const uint16_t high = channel == 0 ? io16(bus, 0x0064u) :
                          channel == 1 ? io16(bus, 0x006Cu) :
                          channel == 2 ? io16(bus, 0x0074u)
                                       : io16(bus, 0x007Cu);
    const bool lengthEnable = (high & 0x4000u) != 0;
    if (lengthEnable && state_.channels[channel].length > 0 &&
        --state_.channels[channel].length == 0)
      state_.channels[channel].enabled = false;
  }
}

void GBAAPU::clockEnvelope(GBABus& bus) {
  for (unsigned channel : {0u, 1u, 3u}) {
    auto& state = state_.channels[channel];
    if (!state.enabled) continue;
    const uint16_t envelope = io16(
        bus, channel == 0 ? 0x0062u : channel == 1 ? 0x0068u : 0x0078u);
    const unsigned period = (envelope >> 8u) & 7u;
    if (period == 0) continue;
    if (state.envelopeTimer > 0) --state.envelopeTimer;
    if (state.envelopeTimer != 0) continue;
    state.envelopeTimer = static_cast<uint8_t>(period);
    if (state.envelopeIncrease) {
      if (state.envelopeVolume < 15u) ++state.envelopeVolume;
    } else if (state.envelopeVolume > 0u) {
      --state.envelopeVolume;
    }
  }
}

void GBAAPU::clockSweep(GBABus& bus) {
  auto& state = state_.channels[0];
  if (!state.enabled) return;
  const uint16_t sweep = io16(bus, 0x0060u);
  const unsigned period = (sweep >> 4u) & 7u;
  const unsigned shift = sweep & 7u;
  if (period == 0) return;
  if (state.sweepTimer > 0) --state.sweepTimer;
  if (state.sweepTimer != 0) return;
  state.sweepTimer = static_cast<uint8_t>(period);
  if (shift == 0) return;
  int delta = state.sweepShadow >> shift;
  if (sweep & 0x0008u) {
    delta = -delta;
    state.sweepNegateUsed = true;
  }
  const int next = state.sweepShadow + delta;
  if (next < 0 || next > 2047) {
    state.enabled = false;
    return;
  }
  state.sweepShadow = static_cast<int16_t>(next);
  state.frequency = static_cast<uint16_t>(next);
  const uint16_t updated = static_cast<uint16_t>(
      (io16(bus, 0x0064u) & 0xF800u) | state.frequency);
  bus.pokeIo16(0x0064u, updated);
  const int check = next + (sweep & 8u ? -(next >> shift) : (next >> shift));
  if (check < 0 || check > 2047) state.enabled = false;
}

void GBAAPU::clockSequencer(GBABus& bus) {
  switch (state_.sequencerStep) {
    case 0:
    case 2:
    case 4:
    case 6:
      clockLength(bus);
      if (state_.sequencerStep == 2 || state_.sequencerStep == 6)
        clockSweep(bus);
      break;
    case 7:
      clockEnvelope(bus);
      break;
    default:
      break;
  }
  state_.sequencerStep = static_cast<uint8_t>((state_.sequencerStep + 1u) & 7u);
}

float GBAAPU::samplePsg(GBABus& bus, unsigned channel, int sampleRate) {
  auto& state = state_.channels[channel];
  const uint16_t frequencyOffset =
      channel == 0 ? 0x0064u
                   : channel == 1 ? 0x006Cu
                                  : channel == 2 ? 0x0074u : 0x007Cu;
  const uint16_t high = io16(bus, frequencyOffset);
  if (high & 0x8000u) {
    triggerChannel(bus, channel, high);
    // The trigger bit is write-only and self-clears on the hardware.
    bus.pokeIo16(frequencyOffset, static_cast<uint16_t>(high & ~0x8000u));
  } else {
    state.frequency = static_cast<uint16_t>(high & 0x07FFu);
  }
  state_.previousControl[channel] =
      static_cast<uint16_t>(high & ~0x8000u);
  if (!state.enabled || (io16(bus, kSoundCnt) & 0x80u) == 0) return 0.0f;

  float wave = -1.0f;
  if (channel < 2) {
    const uint16_t envelope = io16(bus, channel == 0 ? 0x0062u : 0x0068u);
    const unsigned duty = (envelope >> 6u) & 3u;
    const double frequency = 131072.0 / (2048.0 - state.frequency);
    state.phase += phaseIncrement(frequency, sampleRate);
    const unsigned step = static_cast<unsigned>(state.phase >> 29u) & 7u;
    wave = (kDutyMasks[duty] & (1u << step)) ? 1.0f : -1.0f;
  } else if (channel == 2) {
    const uint16_t control = io16(bus, 0x0070u);
    const uint16_t waveControl = io16(bus, 0x0072u);
    if ((control & 0x0080u) == 0) return 0.0f;
    const unsigned divisor = 2048u - state.frequency;
    const double frequency = 2097152.0 / std::max(1u, divisor) / 32.0;
    state.phase += phaseIncrement(frequency, sampleRate);
    const unsigned position = static_cast<unsigned>(state.phase >> 28u) & 31u;
    const uint8_t packed =
        io8(bus, static_cast<uint16_t>(0x0090u + position / 2u));
    const unsigned nibble = (position & 1u) ? packed >> 4u : packed & 15u;
    const unsigned volumeCode = (waveControl >> 13u) & 3u;
    if (volumeCode == 0u) {
      wave = 0.0f;
    } else {
      const unsigned volumeShift = volumeCode == 1u ? 0u
                                   : volumeCode == 2u ? 1u
                                                      : 2u;
      wave = (static_cast<float>(nibble >> volumeShift) / 7.5f) - 1.0f;
    }
  } else {
    const uint16_t noise = io16(bus, 0x007Cu);
    const unsigned ratio = noise & 7u;
    const unsigned shift = (noise >> 4u) & 15u;
    const unsigned divisor = ratio == 0 ? 8u : ratio * 16u;
    const double frequency = 524288.0 / divisor / (1u << shift);
    state_.noisePhase += static_cast<uint64_t>(
        std::max(1.0, frequency * 4294967296.0 / sampleRate));
    while (state_.noisePhase >= 0x10000000u) {
      state_.noisePhase -= 0x10000000u;
      const uint16_t feedback =
          static_cast<uint16_t>(
              (state_.noiseLfsr ^ (state_.noiseLfsr >> 1u)) & 1u);
      state_.noiseLfsr = static_cast<uint16_t>(
          (state_.noiseLfsr >> 1u) | (feedback << 14u));
      if (noise & 8u)
        state_.noiseLfsr = static_cast<uint16_t>(
            (state_.noiseLfsr & ~(1u << 6u)) | (feedback << 6u));
    }
    wave = (state_.noiseLfsr & 1u) ? -1.0f : 1.0f;
  }

  const unsigned volume = channel == 2 ? 15u : state.envelopeVolume;
  return wave * static_cast<float>(volume) / 15.0f * 0.25f;
}

void GBAAPU::mixDirectSound(GBABus& bus, float& left, float& right) {
  const uint16_t control = io16(bus, 0x0082u);
  for (unsigned fifo = 0; fifo < 2; ++fifo) {
    const unsigned volumeBit = fifo == 0 ? 2u : 3u;
    const float volume = (control & (1u << volumeBit)) ? 1.0f : 0.5f;
    const float sample =
        static_cast<float>(state_.currentSamples[fifo]) / 128.0f * volume;
    if (control & (1u << (8u + 4u * fifo))) right += sample;
    if (control & (1u << (9u + 4u * fifo))) left += sample;
  }
}

void GBAAPU::pushAudio(GBABus& bus, int sampleRate, uint64_t frameCycles,
                       std::vector<float>& audio) {
  const std::size_t target = static_cast<std::size_t>(
      (frameCycles * static_cast<uint64_t>(sampleRate)) / kCpuHz);
  const std::size_t current = audio.size() / 2u;
  if (target <= current) return;
  const uint16_t master = io16(bus, kSoundCnt);
  const uint16_t routing = io16(bus, 0x0080u);
  const uint16_t ratio = io16(bus, 0x0082u);
  const float psgRatio = (ratio & 3u) == 0u ? 0.25f :
                         (ratio & 3u) == 1u ? 0.5f : 1.0f;
  const float leftGain = static_cast<float>((routing >> 4u) & 7u) / 7.0f;
  const float rightGain = static_cast<float>(routing & 7u) / 7.0f;
  const uint16_t leftRoute[4] = {1u << 12u, 1u << 13u, 1u << 14u, 1u << 15u};
  const uint16_t rightRoute[4] = {1u << 8u, 1u << 9u, 1u << 10u, 1u << 11u};

  for (std::size_t n = current; n < target; ++n) {
    const uint64_t sampleEndCycle =
        (static_cast<uint64_t>(n + 1u) * kCpuHz) /
        static_cast<uint64_t>(sampleRate);
    const uint64_t sampleStartCycle =
        (static_cast<uint64_t>(n) * kCpuHz) /
        static_cast<uint64_t>(sampleRate);
    state_.sequencerCycles += static_cast<uint32_t>(
        sampleEndCycle - sampleStartCycle);
    while (state_.sequencerCycles >= 32768u) {
      state_.sequencerCycles -= 32768u;
      clockSequencer(bus);
    }
    float left = 0.0f, right = 0.0f;
    if (master & 0x80u) {
      for (unsigned channel = 0; channel < 4; ++channel) {
        const float sample = samplePsg(bus, channel, sampleRate) * psgRatio;
        if (routing & leftRoute[channel]) left += sample;
        if (routing & rightRoute[channel]) right += sample;
      }
      left *= leftGain;
      right *= rightGain;
      mixDirectSound(bus, left, right);
    }
    audio.push_back(std::clamp(left, -1.0f, 1.0f));
    audio.push_back(std::clamp(right, -1.0f, 1.0f));
  }
}

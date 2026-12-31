#include "emulators/audio/gba_apu/GBAAPU.hh"

#include <algorithm>
#include <cmath>
namespace {
constexpr uint16_t kDmaBase = 0x00B0;
constexpr uint16_t kSound1Duty = 0x0062, kSound1Freq = 0x0064,
                   kSound2Duty = 0x0068, kSound2Freq = 0x006C,
                   kSoundCnt = 0x0084;
uint16_t io16(GBABus& b, uint16_t o) { return b.io16(o); }
uint32_t io32(GBABus& b, uint16_t o) { return b.io32(o); }
}  // namespace
void GBAAPU::clockFifos(GBABus& bus, unsigned timer, uint32_t overflows,
                        const std::function<void(unsigned)>& dma) {
  const uint16_t soundControl = io16(bus, 0x0082u);
  for (unsigned fifo = 0; fifo < 2; ++fifo) {
    const unsigned selectedTimer = (soundControl >> (10u + 4u * fifo)) & 1u;
    if (selectedTimer != timer) continue;
    for (uint32_t tick = 0; tick < overflows; ++tick) {
      soundCurrentSample_[fifo] = bus.popSoundFifo(fifo);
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

void GBAAPU::mixDirectSound(GBABus& bus, float& left, float& right) {
  const uint16_t control = io16(bus, 0x0082u);
  for (unsigned fifo = 0; fifo < 2; ++fifo) {
    const unsigned volumeBit = fifo == 0 ? 2u : 3u;
    const float volume = (control & (1u << volumeBit)) ? 1.0f : 0.5f;
    const float sample =
        static_cast<float>(soundCurrentSample_[fifo]) / 128.0f * volume;
    if (control & (1u << (8u + 4u * fifo))) right += sample;
    if (control & (1u << (9u + 4u * fifo))) left += sample;
  }
}

void GBAAPU::pushAudio(GBABus& bus, int sampleRate, uint64_t frameCycles,
                       std::vector<float>& audio) {
  const std::size_t target = static_cast<std::size_t>(
      (static_cast<uint64_t>(frameCycles) * static_cast<uint64_t>(sampleRate)) /
      16777216u);
  const std::size_t current = audio.size() / 2u;
  if (target <= current) return;

  const uint16_t master = io16(bus, kSoundCnt);
  if ((master & 0x80u) == 0) {
    audio.insert(audio.end(), (target - current) * 2u, 0.0f);
    return;
  }
  const uint16_t routing = io16(bus, 0x0080u);
  const uint16_t ratio = io16(bus, 0x0082u);
  const float psgRatio = (ratio & 3u) == 0u   ? 0.25f
                         : (ratio & 3u) == 1u ? 0.5f
                                              : 1.0f;
  const float leftGain = static_cast<float>((routing >> 4u) & 7u) / 7.0f;
  const float rightGain = static_cast<float>(routing & 7u) / 7.0f;
  const uint16_t regs[2] = {kSound1Freq, kSound2Freq};
  const uint16_t envelopes[2] = {kSound1Duty, kSound2Duty};
  const uint16_t routeLeft[2] = {1u << 12u, 1u << 13u};
  const uint16_t routeRight[2] = {1u << 8u, 1u << 9u};
  const uint8_t dutyMasks[4] = {0x01u, 0x81u, 0x87u, 0x7Eu};
  double frequencies[2]{};
  float amplitudes[2]{};
  unsigned duties[2]{};
  bool enabled[2]{};
  for (unsigned channel = 0; channel < 2; ++channel) {
    const uint16_t frequency = io16(bus, regs[channel]);
    const uint16_t envelope = io16(bus, envelopes[channel]);
    const unsigned period = 2048u - (frequency & 0x07FFu);
    frequencies[channel] = 131072.0 / static_cast<double>(std::max(1u, period));
    amplitudes[channel] = static_cast<float>((envelope >> 12u) & 15u) / 15.0f;
    duties[channel] = (envelope >> 6u) & 3u;
    enabled[channel] = (frequency & 0x8000u) != 0;
  }
  for (std::size_t n = current; n < target; ++n) {
    float left = 0.0f, right = 0.0f;
    for (unsigned channel = 0; channel < 2; ++channel) {
      if (!enabled[channel]) continue;
      squarePhase_[channel] +=
          frequencies[channel] / static_cast<double>(sampleRate);
      squarePhase_[channel] -= std::floor(squarePhase_[channel]);
      const unsigned step =
          static_cast<unsigned>(squarePhase_[channel] * 8.0) & 7u;
      const float wave =
          (dutyMasks[duties[channel]] & (1u << step)) ? 1.0f : -1.0f;
      const float sample = wave * amplitudes[channel] * psgRatio * 0.25f;
      if (routing & routeLeft[channel]) left += sample;
      if (routing & routeRight[channel]) right += sample;
    }
    // The PSG master volume does not attenuate Direct Sound.
    left *= leftGain;
    right *= rightGain;
    mixDirectSound(bus, left, right);
    audio.push_back(std::clamp(left, -1.0f, 1.0f));
    audio.push_back(std::clamp(right, -1.0f, 1.0f));
  }
}

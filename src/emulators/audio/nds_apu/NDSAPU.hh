#pragma once

#include <array>
#include <cstdint>
#include <vector>

class NDSBus;

/// Initial Nintendo DS 16-channel sound engine.
/// Supports PCM8/PCM16 and IMA ADPCM playback, timer-driven sample stepping,
/// looping for PCM, per-channel volume/pan and stereo mixing. PSG/noise,
/// capture and hardware-accurate channel timing remain separate work.
class NDSAPU {
 public:
  static constexpr unsigned kChannelCount = 16u;
  static constexpr uint32_t kArm7ClockHz = 33513982u;

  struct ChannelState {
    uint32_t address = 0;
    uint32_t position = 0;
    uint32_t loopPoint = 0;
    uint32_t length = 0;
    uint16_t timer = 0;
    uint32_t timerCounter = 0;
    uint8_t format = 0;
    uint8_t psgDuty = 0;
    uint8_t psgPhase = 0;
    uint16_t noiseLfsr = 0x7FFFu;
    uint8_t volume = 0;
    uint8_t volumeShift = 0;
    uint8_t pan = 64;
    int16_t currentSample = 0;
    int32_t adpcmPredictor = 0;
    uint8_t adpcmStepIndex = 0;
    bool adpcmHighNibble = false;
    bool stopPending = false;
    bool active = false;
  };

  void reset();
  void process(NDSBus& bus, uint64_t arm7Cycles, int sampleRate,
               std::vector<float>& interleavedStereo);
  const std::array<ChannelState, kChannelCount>& channels() const {
    return channels_;
  }

 private:
  std::array<ChannelState, kChannelCount> channels_{};
  uint64_t sampleClockRemainder_ = 0;
  uint64_t cycleRemainder_ = 0;

  void startChannel(NDSBus& bus, unsigned channel);
  void advanceChannel(NDSBus& bus, unsigned channel, uint32_t cycles);
  int16_t readSample(const NDSBus& bus, const ChannelState& channel) const;
  int16_t decodeAdpcmNibble(ChannelState& channel, uint8_t nibble) const;
  void mixFrame(NDSBus& bus, std::vector<float>& output) const;
};

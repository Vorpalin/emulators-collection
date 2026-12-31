#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

#include "emulators/bus/gba_bus/GBABus.hh"

class GBAAPU {
 public:
  struct ChannelState {
    uint32_t phase = 0;
    uint16_t frequency = 0;
    uint16_t length = 0;
    uint8_t envelopeVolume = 0;
    uint8_t envelopeTimer = 0;
    uint8_t sweepTimer = 0;
    int16_t sweepShadow = 0;
    bool enabled = false;
    bool envelopeIncrease = false;
    bool sweepNegateUsed = false;
  };

  struct State {
    std::array<double, 2> squarePhase{};
    std::array<int8_t, 2> currentSamples{};
    std::array<ChannelState, 4> channels{};
    uint32_t sequencerCycles = 0;
    uint8_t sequencerStep = 0;
    uint8_t wavePosition = 0;
    uint16_t noiseLfsr = 0x7FFF;
    uint8_t noiseDivider = 0;
    std::array<uint16_t, 4> previousControl{};
  };

  void reset();
  const std::array<double, 2>& squarePhase() const {
    return state_.squarePhase;
  }
  const std::array<int8_t, 2>& currentSamples() const {
    return state_.currentSamples;
  }
  const State& state() const { return state_; }
  void restoreState(const State& state) { state_ = state; }
  void restoreState(const std::array<double, 2>& phase,
                    const std::array<int8_t, 2>& samples) {
    state_.squarePhase = phase;
    state_.currentSamples = samples;
  }
  void clockFifos(GBABus&, unsigned, uint32_t,
                  const std::function<void(unsigned)>&);
  void pushAudio(GBABus&, int, uint64_t, std::vector<float>&);

 private:
  void clockSequencer(GBABus&);
  void triggerChannel(GBABus&, unsigned, uint16_t);
  void clockLength(GBABus&);
  void clockEnvelope(GBABus&);
  void clockSweep(GBABus&);
  float samplePsg(GBABus&, unsigned, int);
  void mixDirectSound(GBABus&, float&, float&);
  State state_{};
};

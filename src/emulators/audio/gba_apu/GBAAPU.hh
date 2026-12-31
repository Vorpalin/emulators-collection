#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

#include "emulators/bus/gba_bus/GBABus.hh"
class GBAAPU {
 public:
  void reset() {
    squarePhase_.fill(0.0);
    soundCurrentSample_.fill(0);
  }
  const std::array<double, 2>& squarePhase() const { return squarePhase_; }
  const std::array<int8_t, 2>& currentSamples() const {
    return soundCurrentSample_;
  }
  void restoreState(const std::array<double, 2>& phase,
                    const std::array<int8_t, 2>& samples) {
    squarePhase_ = phase;
    soundCurrentSample_ = samples;
  }
  void clockFifos(GBABus&, unsigned, uint32_t,
                  const std::function<void(unsigned)>&);
  void pushAudio(GBABus&, int, uint64_t, std::vector<float>&);

 private:
  void mixDirectSound(GBABus&, float&, float&);
  std::array<double, 2> squarePhase_{};
  std::array<int8_t, 2> soundCurrentSample_{};
};

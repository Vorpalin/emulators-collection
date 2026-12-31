#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "emulators/audio/gba_apu/GBAAPU.hh"

namespace {
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
void set(GBABus& bus, uint16_t offset, uint16_t value) {
  bus.pokeIo16(offset, value);
}
void testSquareEnvelopeAndLength() {
  GBABus bus;
  GBAAPU apu;
  std::vector<float> audio;
  set(bus, 0x0080u, 0x0077u);
  set(bus, 0x0084u, 0x0080u);
  set(bus, 0x0062u, 0xF280u);  // Duty 2, increasing envelope, period 2.
  set(bus, 0x0064u, 0xC200u);  // Trigger, length enabled, frequency.
  apu.pushAudio(bus, 48000, 280896, audio);
  require(!audio.empty(), "square channel produces an audio frame");
  bool nonzero = false;
  for (float sample : audio) nonzero = nonzero || sample != 0.0f;
  require(nonzero, "square channel is routed to stereo output");
  require(apu.state().channels[0].enabled,
          "square channel remains active before its length expires");
  const auto saved = apu.state();
  GBAAPU restored;
  restored.restoreState(saved);
  require(restored.state().channels[0].phase == saved.channels[0].phase &&
              restored.state().sequencerStep == saved.sequencerStep,
          "PSG sequencer and oscillator state can be restored");
}
void testWaveAndNoise() {
  GBABus bus;
  GBAAPU apu;
  std::vector<float> audio;
  set(bus, 0x0080u, 0x0077u);
  set(bus, 0x0084u, 0x0080u);
  set(bus, 0x0070u, 0x0080u);  // Enable wave RAM playback.
  for (unsigned i = 0; i < 16; ++i)
    bus.pokeIo16(0x0090u + i * 2u, 0xF1E2u);
  set(bus, 0x0072u, 0xFF00u);
  set(bus, 0x0074u, 0x8000u | 0x4000u | 0x0700u);
  set(bus, 0x0078u, 0xF280u);
  set(bus, 0x007Cu, 0x8000u | 0x4000u | 0x0003u);
  apu.pushAudio(bus, 48000, 280896, audio);
  bool nonzero = false;
  for (float sample : audio) nonzero = nonzero || sample != 0.0f;
  require(nonzero, "wave and noise channels contribute to audio output");
  require(apu.state().noiseLfsr != 0x7FFFu,
          "noise channel advances its LFSR");
}
}  // namespace

int main() {
  try {
    testSquareEnvelopeAndLength();
    testWaveAndNoise();
  } catch (const std::exception& error) {
    std::cerr << "FAIL: " << error.what() << '\n';
    return 1;
  }
  std::cout << "GBA APU tests passed\n";
}

// Synthetic Game Boy channel 1 frequency-sweep regressions.
#include <cassert>
#include <cstdint>

#include "emulators/audio/APU/APU.hh"

namespace {
void configureChannel1(APU& apu, uint16_t frequency, uint8_t sweep) {
  apu.write(0xFF26, 0x80);
  apu.write(0xFF10, sweep);
  apu.write(0xFF11, 0x80);
  apu.write(0xFF12, 0xF0);
  apu.write(0xFF13, static_cast<uint8_t>(frequency & 0xFF));
  apu.write(0xFF14, static_cast<uint8_t>(0x80 | ((frequency >> 8) & 0x07)));
}
}  // namespace

int main() {
  APU apu;
  configureChannel1(apu, 1000, 0x11);
  auto state = apu.getState();
  assert(state.channel1.enabled);
  assert(state.channel1.shadowFrequency == 1000);

  apu.tick(8192);
  assert(apu.getState().channel1.shadowFrequency == 1000);
  apu.tick(8192);
  state = apu.getState();
  assert(state.channel1.enabled);
  assert(state.channel1.shadowFrequency == 1500);
  assert(state.channel1.nr13 == static_cast<uint8_t>(1500 & 0xFF));
  assert((state.channel1.nr14 & 0x07) == ((1500 >> 8) & 0x07));

  APU overflow;
  configureChannel1(overflow, 1500, 0x11);
  assert(!overflow.getState().channel1.enabled);
  return 0;
}

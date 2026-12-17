// Synthetic Game Boy APU frame-sequencer regressions.
#include <cassert>

#include "emulators/audio/APU/APU.hh"

int main() {
  APU apu;
  apu.write(0xFF26, 0x80);  // Power on.
  apu.write(0xFF11, 0x3F);  // Channel 1 length = 1.
  apu.write(0xFF12, 0x19);  // Initial volume 1, increase, envelope period 1.
  apu.write(0xFF14, 0xC0);  // Trigger and enable length counter.

  auto state = apu.getState();
  assert(state.channel1.enabled);
  assert(state.channel1.length == 1);
  assert(state.channel1.volume == 1);

  // The frame sequencer clocks length on steps 2, 4, 6 and 0.
  apu.stepFrame();  // Step 1: no length clock.
  assert(apu.getState().channel1.enabled);
  apu.stepFrame();  // Step 2: length reaches zero and disables the channel.
  state = apu.getState();
  assert(state.channel1.length == 0);
  assert(!state.channel1.enabled);

  // Envelope clocking occurs on step 7. Restart the channel and verify that
  // one envelope period increases the volume by one.
  apu.write(0xFF11, 0x00);  // Length = 64.
  apu.write(0xFF12, 0x19);
  apu.write(0xFF14, 0x80);
  state = apu.getState();
  assert(state.channel1.enabled);
  assert(state.channel1.volume == 1);
  while (state.frameStep != 6) {
    apu.stepFrame();
    state = apu.getState();
  }
  apu.stepFrame();  // Step 7.
  state = apu.getState();
  assert(state.channel1.volume == 2);
  assert(state.channel1.envelopeTimer == 1);

  // The register-visible NR52 status reflects active channels.
  assert((apu.read(0xFF26) & 0x01) != 0);
  return 0;
}

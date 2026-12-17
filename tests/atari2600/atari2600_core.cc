// Synthetic Atari 2600 component regressions. No ROM download required.
#include <cassert>
#include <cstdint>

#include "emulators/ppu/TIA1A/TIA1A.hh"
#include "emulators/processor/MOS6532/MOS6532.hh"

namespace {

void testRiotRamAndPorts() {
  MOS6532 riot;
  riot.write(0x12, 0xA5);
  assert(riot.read(0x12) == 0xA5);

  riot.write(0x81, 0xF0);  // DDRA: upper nibble is output.
  riot.setSwcha(0x0F);
  riot.write(0x80, 0xA0);
  assert(riot.read(0x80) == 0xAF);

  const auto saved = riot.getState();
  MOS6532 restored;
  restored.setState(saved);
  assert(restored.read(0x12) == 0xA5);
  assert(restored.read(0x80) == 0xAF);
}

void testRiotIntervalTimer() {
  MOS6532 riot;
  riot.write(0x94, 0x01);  // TIM1T: two CPU cycles until underflow.
  riot.update(1);
  assert(riot.read(0x84) == 1);
  riot.update(1);
  assert(riot.read(0x84) == 0);
  assert((riot.read(0x85) & 0x80) != 0);
  assert((riot.read(0x85) & 0x80) == 0);  // TIMINT read clears the flag.

  riot.write(0x95, 0x01);  // TIM8T: two eight-cycle intervals.
  riot.update(15);
  assert(riot.read(0x84) == 1);
  riot.update(1);
  assert(riot.read(0x84) == 0);
}

void testTiaRenderingAndWsync() {
  TIA1A tia;
  tia.write(0x09, 0x2E);  // COLUBK.
  for (int i = 0; i < TIA1A::kHBlank + 1; ++i) tia.tick();
  assert(tia.frame()[0] == 0x2E);

  tia.write(0x02, 0);  // WSYNC halts the CPU until the end of this scanline.
  assert(tia.cpuHalted());
  for (int i = 0; i < TIA1A::kLineClocks; ++i) tia.tick();
  assert(!tia.cpuHalted());

  const auto saved = tia.getState();
  TIA1A restored;
  restored.setState(saved);
  assert(restored.getState().colubk == saved.colubk);
  assert(restored.getState().p_pos == saved.p_pos);
}

}  // namespace

int main() {
  testRiotRamAndPorts();
  testRiotIntervalTimer();
  testTiaRenderingAndWsync();
  return 0;
}

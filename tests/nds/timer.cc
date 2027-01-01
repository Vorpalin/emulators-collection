#include "emulators/interrupt_controller/nds_interrupt_controller/NDSInterruptController.hh"
#include "emulators/timer/nds_timer/NDSTimer.hh"

#include <cassert>
#include <cstdint>

int main() {
  using Cpu = NDSInterruptController::Cpu;
  NDSInterruptController interrupts;
  NDSTimer timers(interrupts, Cpu::Arm9);

  // Timer 0: direct clock, reload and overflow IRQ.
  timers.writeReload(0, 0xFFFEu);
  timers.writeControl(0, 0x00C0u);
  interrupts.setIme(Cpu::Arm9, 1u);
  interrupts.setIe(Cpu::Arm9, 1u << 3u);
  timers.tick(1u);
  assert(timers.readCounter(0) == 0xFFFFu);
  assert(interrupts.flags(Cpu::Arm9) == 0u);
  timers.tick(1u);
  assert(timers.readCounter(0) == 0xFFFEu);
  assert(interrupts.flags(Cpu::Arm9) == (1u << 3u));
  assert(interrupts.irqLine(Cpu::Arm9));

  // Prescaler phase is retained across partial advances.
  timers.reset();
  timers.writeReload(0, 0xFFFEu);
  timers.writeControl(0, 0x00C1u);  // divide by 64, IRQ enabled
  timers.tick(63u);
  assert(timers.readCounter(0) == 0xFFFEu);
  timers.tick(1u);
  assert(timers.readCounter(0) == 0xFFFFu);
  timers.tick(64u);
  assert(timers.readCounter(0) == 0xFFFEu);

  // Timer 1 cascades from timer 0 overflows.
  timers.reset();
  timers.writeReload(0, 0xFFFFu);
  timers.writeReload(1, 0x1234u);
  timers.writeControl(0, 0x0080u);
  timers.writeControl(1, 0x0084u);
  timers.tick(1u);
  assert(timers.readCounter(1) == 0x1235u);

  // Register mapping exposes counter/control and ignores out-of-range writes.
  assert(timers.readRegister(NDSTimer::kTimerBase + 4u) == 0x1235u);
  assert(timers.readRegister(NDSTimer::kTimerBase + 6u) == 0x0084u);
  timers.writeRegister(NDSTimer::kTimerBase + 0x20u, 0xFFFFu);
  assert(timers.readRegister(NDSTimer::kTimerBase + 0x20u) == 0xFFFFu);
  return 0;
}

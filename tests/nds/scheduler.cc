#include "emulators/interrupt_controller/nds_interrupt_controller/NDSInterruptController.hh"
#include "emulators/scheduler/nds_scheduler/NDSScheduler.hh"
#include "emulators/timer/nds_timer/NDSTimer.hh"

#include <cassert>
#include <stdexcept>
#include <vector>

int main() {
  NDSInterruptController interrupts;
  NDSTimer arm9Timers(interrupts, NDSInterruptController::Cpu::Arm9);
  NDSTimer arm7Timers(interrupts, NDSInterruptController::Cpu::Arm7);
  NDSScheduler scheduler(arm9Timers, arm7Timers);

  unsigned arm9Instructions = 0;
  unsigned arm7Instructions = 0;
  std::vector<std::pair<NDSScheduler::Cpu, unsigned>> peripheralTicks;
  scheduler.setPeripheralTick(
      [&](NDSScheduler::Cpu cpu, unsigned cycles) {
        peripheralTicks.emplace_back(cpu, cycles);
      });

  scheduler.runFor(
      12,
      [&]() {
        ++arm9Instructions;
        return 3u;
      },
      [&]() {
        ++arm7Instructions;
        return 2u;
      });

  assert(scheduler.masterTime() == 12);
  assert(scheduler.arm9Time() >= 12);
  assert(scheduler.arm7Time() * 2u >= 12);
  assert(arm9Instructions > 0);
  assert(arm7Instructions > 0);
  assert(!peripheralTicks.empty());

  const auto arm9Before = arm9Instructions;
  const auto arm7Before = arm7Instructions;
  scheduler.runFor(
      6,
      [&]() {
        ++arm9Instructions;
        return 1u;
      },
      [&]() {
        ++arm7Instructions;
        return 1u;
      });
  assert(scheduler.masterTime() == 18);
  assert(arm9Instructions > arm9Before);
  assert(arm7Instructions > arm7Before);

  bool rejectedZeroCycles = false;
  try {
    scheduler.runFor(1, [] { return 0u; }, [] { return 1u; });
  } catch (const std::runtime_error&) {
    rejectedZeroCycles = true;
  }
  assert(rejectedZeroCycles);

  // Peripheral time must be invariant when a frame is split into scanline
  // slices; the ARM7 half-cycle remainder must survive each boundary.
  NDSInterruptController wholeInterrupts;
  NDSInterruptController splitInterrupts;
  NDSTimer whole9(wholeInterrupts, NDSInterruptController::Cpu::Arm9);
  NDSTimer whole7(wholeInterrupts, NDSInterruptController::Cpu::Arm7);
  NDSTimer split9(splitInterrupts, NDSInterruptController::Cpu::Arm9);
  NDSTimer split7(splitInterrupts, NDSInterruptController::Cpu::Arm7);
  NDSScheduler whole(whole9, whole7);
  NDSScheduler split(split9, split7);
  whole9.writeReload(0u, 0xFFF0u);
  whole9.writeControl(0u, 0x0081u);
  whole7.writeReload(0u, 0xFFF0u);
  whole7.writeControl(0u, 0x0080u);
  split9.writeReload(0u, 0xFFF0u);
  split9.writeControl(0u, 0x0081u);
  split7.writeReload(0u, 0xFFF0u);
  split7.writeControl(0u, 0x0080u);
  const auto step = [] { return 1u; };
  whole.runFor(127u, step, step);
  split.runFor(32u, step, step);
  split.runFor(32u, step, step);
  split.runFor(32u, step, step);
  split.runFor(31u, step, step);
  assert(whole9.readCounter(0u) == split9.readCounter(0u));
  assert(whole7.readCounter(0u) == split7.readCounter(0u));
  assert(whole.masterTime() == split.masterTime());
}

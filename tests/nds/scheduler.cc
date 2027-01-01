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
}

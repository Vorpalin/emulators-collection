#pragma once

#include "emulators/timer/nds_timer/NDSTimer.hh"

#include <cstdint>
#include <functional>

/// Deterministic instruction-boundary scheduler for the two Nintendo DS CPUs.
///
/// Time is measured in ARM9 clock cycles. ARM7 cycles are converted at the
/// hardware 2:1 ARM9:ARM7 clock ratio. Each CPU callback executes one
/// instruction and returns the number of cycles consumed by that instruction.
class NDSScheduler {
 public:
  using Cpu = NDSInterruptController::Cpu;
  using CpuStep = std::function<unsigned()>;
  using PeripheralTick = std::function<void(Cpu, unsigned)>;

  NDSScheduler(NDSTimer& arm9Timers, NDSTimer& arm7Timers);

  void reset();
  void setPeripheralTick(PeripheralTick callback);

  /// Run both CPUs until each has reached or passed the requested master time.
  /// An instruction is never interrupted, so the final time can overshoot by
  /// at most one instruction per CPU.
  void runFor(uint64_t masterCycles, const CpuStep& arm9Step,
              const CpuStep& arm7Step);

  uint64_t masterTime() const { return masterTime_; }
  uint64_t arm9Time() const { return arm9Time_; }
  uint64_t arm7Time() const { return arm7Time_; }

 private:
  NDSTimer& arm9Timers_;
  NDSTimer& arm7Timers_;
  PeripheralTick peripheralTick_{};
  uint64_t masterTime_ = 0;
  uint64_t arm9Time_ = 0;
  uint64_t arm7Time_ = 0;
  uint8_t arm7HalfCycle_ = 0;

  void advancePeripheralsTo(uint64_t target);
  void tickTimer(NDSTimer& timer, uint64_t cycles);
};

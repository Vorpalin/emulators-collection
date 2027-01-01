#include "emulators/scheduler/nds_scheduler/NDSScheduler.hh"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

NDSScheduler::NDSScheduler(NDSTimer& arm9Timers, NDSTimer& arm7Timers)
    : arm9Timers_(arm9Timers), arm7Timers_(arm7Timers) {}

void NDSScheduler::reset() {
  masterTime_ = 0;
  arm9Time_ = 0;
  arm7Time_ = 0;
  arm7HalfCycle_ = 0;
}

void NDSScheduler::setPeripheralTick(PeripheralTick callback) {
  peripheralTick_ = std::move(callback);
}

void NDSScheduler::tickTimer(NDSTimer& timer, uint64_t cycles) {
  while (cycles != 0) {
    const auto slice = static_cast<uint32_t>(
        std::min<uint64_t>(cycles, std::numeric_limits<uint32_t>::max()));
    timer.tick(slice);
    cycles -= slice;
  }
}

void NDSScheduler::advancePeripheralsTo(uint64_t target) {
  if (target <= masterTime_) return;
  const uint64_t elapsed = target - masterTime_;
  tickTimer(arm9Timers_, elapsed);

  // The ARM7 clock is half the ARM9 clock. Carry the fractional half-cycle
  // across advances so splitting a run does not change timer results.
  const uint64_t arm7Numerator = elapsed + arm7HalfCycle_;
  const uint64_t arm7Cycles = arm7Numerator / 2u;
  arm7HalfCycle_ = static_cast<uint8_t>(arm7Numerator & 1u);
  tickTimer(arm7Timers_, arm7Cycles);

  if (peripheralTick_) {
    uint64_t remaining = elapsed;
    while (remaining != 0) {
      const auto slice = static_cast<unsigned>(
          std::min<uint64_t>(remaining, std::numeric_limits<unsigned>::max()));
      peripheralTick_(Cpu::Arm9, slice);
      remaining -= slice;
    }
    uint64_t remainingArm7 = arm7Cycles;
    while (remainingArm7 != 0) {
      const auto slice = static_cast<unsigned>(std::min<uint64_t>(
          remainingArm7, std::numeric_limits<unsigned>::max()));
      peripheralTick_(Cpu::Arm7, slice);
      remainingArm7 -= slice;
    }
  }
  masterTime_ = target;
}

void NDSScheduler::runFor(uint64_t masterCycles, const CpuStep& arm9Step,
                          const CpuStep& arm7Step) {
  if (!arm9Step || !arm7Step)
    throw std::invalid_argument("NDSScheduler requires both CPU step callbacks");
  if (masterCycles > std::numeric_limits<uint64_t>::max() - masterTime_)
    throw std::overflow_error("NDSScheduler master clock overflow");

  const uint64_t target = masterTime_ + masterCycles;
  while (true) {
    const uint64_t arm7MasterTime =
        arm7Time_ > std::numeric_limits<uint64_t>::max() / 2u
            ? std::numeric_limits<uint64_t>::max()
            : arm7Time_ * 2u;
    if (std::min(arm9Time_, arm7MasterTime) >= target) break;
    if (arm9Time_ <= arm7MasterTime) {
      advancePeripheralsTo(arm9Time_);
      const unsigned cycles = arm9Step();
      if (cycles == 0)
        throw std::runtime_error("ARM9 step callback returned zero cycles");
      if (cycles > std::numeric_limits<uint64_t>::max() - arm9Time_)
        throw std::overflow_error("NDSScheduler ARM9 clock overflow");
      arm9Time_ += cycles;
    } else {
      advancePeripheralsTo(arm7MasterTime);
      const unsigned cycles = arm7Step();
      if (cycles == 0)
        throw std::runtime_error("ARM7 step callback returned zero cycles");
      if (cycles > std::numeric_limits<uint64_t>::max() - arm7Time_)
        throw std::overflow_error("NDSScheduler ARM7 clock overflow");
      arm7Time_ += cycles;
    }
  }
  advancePeripheralsTo(target);
}

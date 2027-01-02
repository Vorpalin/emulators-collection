#pragma once

#include "emulators/interrupt_controller/nds_interrupt_controller/NDSInterruptController.hh"

#include <array>
#include <cstdint>

/// Four 16-bit hardware timers for one Nintendo DS processor.
class NDSTimer {
 public:
  using Cpu = NDSInterruptController::Cpu;
  static constexpr uint32_t kTimerBase = 0x04000100u;
  static constexpr unsigned kTimerCount = 4;

  NDSTimer(NDSInterruptController& interrupts, Cpu cpu);

  void reset();
  void writeReload(unsigned timer, uint16_t value);
  void writeControl(unsigned timer, uint16_t value);
  uint16_t readCounter(unsigned timer) const;
  uint16_t readControl(unsigned timer) const;
  uint16_t readRegister(uint32_t address) const;
  void writeRegister(uint32_t address, uint16_t value);

  /// Advance this processor's timers by CPU clock cycles.
  void tick(uint32_t cycles);

 private:
  struct Channel {
    uint16_t reload = 0;
    uint16_t counter = 0;
    uint16_t control = 0;
    uint32_t prescalerPhase = 0;
  };

  NDSInterruptController& interrupts_;
  Cpu cpu_;
  std::array<Channel, kTimerCount> channels_{};

  static uint32_t prescaler(uint16_t control);
  void increment(unsigned timer);
  void incrementCascade(unsigned timer);
};

#pragma once

#include "emulators/bus/nds_bus/NDSBus.hh"
#include "emulators/interrupt_controller/nds_interrupt_controller/NDSInterruptController.hh"
#include "emulators/cpu/ARM7TDMI/ARM7TDMI.hh"

#include <cstdint>

/// Nintendo DS ARM7TDMI integration with the shared DS bus.
///
/// BIOS boot mapping, interrupt wiring and exact wait-state accounting remain
/// responsibilities of the containing machine.
class NDSARM7 {
 public:
  explicit NDSARM7(NDSBus& bus,
                    NDSInterruptController* interrupts = nullptr);
  void attachInterruptController(NDSInterruptController& interrupts);

  void reset(uint32_t entryPoint = 0);
  unsigned step();

  ARM7TDMI& core() { return core_; }
  const ARM7TDMI& core() const { return core_; }

 private:
  NDSBus& bus_;
  NDSInterruptController* interrupts_ = nullptr;
  ARM7TDMI core_;
};

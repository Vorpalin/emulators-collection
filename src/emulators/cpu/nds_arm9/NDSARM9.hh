#pragma once

#include "emulators/cpu/nds_arm9_state/NDSARM9State.hh"
#include "emulators/cpu/nds_cp15/NDSCP15.hh"
#include "emulators/bus/nds_arm9_memory/NDSARM9Memory.hh"
#include "emulators/interrupt_controller/nds_interrupt_controller/NDSInterruptController.hh"

#include <cstdint>
#include <functional>

/// ARM/Thumb execution core for the DS ARM946E-S (ARMv5TE subset).
/// Cache, bus timing and a few implementation-specific edge cases remain subject to hardware validation.
class NDSARM9 {
 public:
  using Read8 = std::function<uint8_t(uint32_t)>;
  using Read32 = std::function<uint32_t(uint32_t)>;
  using Write8 = std::function<void(uint32_t, uint8_t)>;
  using Write32 = std::function<void(uint32_t, uint32_t)>;
  using Fetch32 = std::function<uint32_t(uint32_t)>;

  struct AbortInfo {
    uint32_t address = 0;
    bool instructionFetch = false;
    bool write = false;
    bool valid = false;
  };

  NDSARM9();
  ~NDSARM9();
  void reset();
  AbortInfo lastAbortInfo() const { return lastAbortInfo_; }
  NDSARM9State& state() { return state_; }
  const NDSARM9State& state() const { return state_; }
  void setMemoryCallbacks(Read8 read8, Read32 read32,
                          Write8 write8, Write32 write32,
                          Fetch32 fetch32 = {});
  void attachMemory(NDSARM9Memory& memory);
  void attachCP15(NDSCP15& cp15);
  void attachInterruptController(NDSInterruptController& interrupts);
  unsigned step();
  /// Returning true means the call was serviced without an exception.
  using SoftwareInterrupt = std::function<bool(uint32_t number)>;
  void setSoftwareInterruptHandler(SoftwareInterrupt handler) {
    swiHandler_ = std::move(handler);
  }
  void setExceptionBase(uint32_t base) { exceptionBase_ = base; }
  uint32_t undefinedCount() const { return undefinedCount_; }
  uint32_t firstUndefinedPc() const { return firstUndefinedPc_; }
  void setIrqLine(bool asserted) { irqLine_ = asserted; }
  void setFiqLine(bool asserted) { fiqLine_ = asserted; }
  /// Enter an ARM946E-S abort for a faulting instruction address.
  /// Prefetch abort LR is fault PC+4; data abort LR is fault PC+8.
  void enterPrefetchAbort(uint32_t faultInstructionAddress);
  void enterDataAbort(uint32_t faultInstructionAddress);
  void executeArmInstruction(uint32_t instruction);
  void executeThumbInstruction(uint16_t instruction);
  bool lastStepFlushedPipeline() const { return pipelineFlushed_; }

 private:
  struct ShifterResult { uint32_t value; bool carry; };
  bool conditionPassed(uint32_t condition) const;
  ShifterResult operand2(uint32_t instruction) const;
  void writeResult(uint32_t rd, uint32_t value, bool setFlags,
                   bool carry, bool overflow, bool arithmetic);
  void undefinedInstruction();
  bool loadWritePc(uint32_t value);

  void storeHalf(uint32_t address, uint16_t value);
  void softwareInterrupt(uint32_t number, uint32_t returnAddress);

  NDSARM9State state_{};
  std::function<void(uint32_t, uint16_t)> write16_{};
  SoftwareInterrupt swiHandler_{};
  uint32_t exceptionBase_ = 0;
  uint32_t undefinedCount_ = 0;
  uint32_t firstUndefinedPc_ = 0;
  NDSCP15* cp15_ = nullptr;
  NDSInterruptController* interrupts_ = nullptr;
  Read8 read8_{};
  Read32 read32_{};
  Write8 write8_{};
  Write32 write32_{};
  Fetch32 fetch32_{};
  bool pipelineFlushed_ = false;
  bool irqLine_ = false;
  bool fiqLine_ = false;
  bool forceUserAccess_ = false;
  bool waitingForInterrupt_ = false;
  bool pendingAbortBaseRestoreValid_ = false;
  uint32_t pendingAbortBaseRestoreRegister_ = 0;
  uint32_t pendingAbortBaseRestoreValue_ = 0;
  AbortInfo lastAbortInfo_{};
};

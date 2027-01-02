#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <exception>
#include <utility>

/**
 * @file ARM7TDMI.hh
 * @brief ARM7TDMI architectural state, banked registers and ALU primitives.
 *
 * The core models architectural state and a growing subset of ARMv4T
 * instruction execution independently of bus access and cycle timing.
 */
class ARM7TDMI {
 public:
  enum Register : std::size_t {
    kR0 = 0,
    kR1,
    kR2,
    kR3,
    kR4,
    kR5,
    kR6,
    kR7,
    kR8,
    kR9,
    kR10,
    kR11,
    kR12,
    kSp,
    kLr,
    kPc
  };

  enum class Mode : uint32_t {
    kUser = 0x10,
    kFiq = 0x11,
    kIrq = 0x12,
    kSupervisor = 0x13,
    kAbort = 0x17,
    kUndefined = 0x1B,
    kSystem = 0x1F
  };

  enum Condition : uint8_t {
    kEQ = 0x0,
    kNE = 0x1,
    kCS = 0x2,
    kCC = 0x3,
    kMI = 0x4,
    kPL = 0x5,
    kVS = 0x6,
    kVC = 0x7,
    kHI = 0x8,
    kLS = 0x9,
    kGE = 0xA,
    kLT = 0xB,
    kGT = 0xC,
    kLE = 0xD,
    kAL = 0xE,
    kNV = 0xF
  };

  static constexpr uint32_t kFlagN = 1u << 31;
  static constexpr uint32_t kFlagZ = 1u << 30;
  static constexpr uint32_t kFlagC = 1u << 29;
  static constexpr uint32_t kFlagV = 1u << 28;
  static constexpr uint32_t kFlagF = 1u << 6;
  static constexpr uint32_t kFlagI = 1u << 7;
  static constexpr uint32_t kFlagT = 1u << 5;
  static constexpr uint32_t kModeMask = 0x1Fu;

  class MemoryAccessFault : public std::exception {
   public:
    MemoryAccessFault(uint32_t address, bool instructionFetch, bool writeAccess)
        : address_(address), instructionFetch_(instructionFetch),
          writeAccess_(writeAccess) {}
    uint32_t address() const { return address_; }
    bool instructionFetch() const { return instructionFetch_; }
    bool writeAccess() const { return writeAccess_; }
    const char* what() const noexcept override {
      return "ARM7TDMI memory access aborted";
    }

   private:
    uint32_t address_;
    bool instructionFetch_;
    bool writeAccess_;
  };

  struct AbortInfo {
    uint32_t address = 0;
    bool instructionFetch = false;
    bool write = false;
    bool valid = false;
  };

  struct AddResult {
    uint32_t value;
    bool carry;
    bool overflow;
  };
  struct BankState {
    std::array<uint32_t, 2> r13r14{};
    uint32_t spsr = 0;
  };
  struct State {
    std::array<uint32_t, 16> registers{};
    std::array<uint32_t, 7> userR8R14{};
    std::array<uint32_t, 7> fiqR8R14{};
    std::array<BankState, 5> exceptionBanks{};
    uint32_t cpsr = 0;
  };
  State state() const;
  bool restoreState(const State& state);

  ARM7TDMI();
  void reset();
  AbortInfo lastAbortInfo() const { return lastAbortInfo_; }

  uint32_t reg(std::size_t index) const;
  void setReg(std::size_t index, uint32_t value);

  uint32_t cpsr() const { return cpsr_; }
  void setCpsr(uint32_t value);
  Mode mode() const { return static_cast<Mode>(cpsr_ & kModeMask); }
  bool thumbState() const { return (cpsr_ & kFlagT) != 0; }

  bool hasSpsr() const;
  uint32_t spsr() const;
  void setSpsr(uint32_t value);

  // returnAddress must include the ARM7TDMI exception-specific pipeline offset.
  void enterException(Mode targetMode, uint32_t vectorAddress,
                      uint32_t returnAddress);
  void returnFromException();
  /// Enter ARMv4T abort modes for a fault at the supplied instruction address.
  /// Data abort LR is fault PC+8; prefetch abort LR is fault PC+4.
  void enterDataAbort(uint32_t faultInstructionAddress);
  void enterPrefetchAbort(uint32_t faultInstructionAddress);

  bool flagN() const { return (cpsr_ & kFlagN) != 0; }
  bool flagZ() const { return (cpsr_ & kFlagZ) != 0; }
  bool flagC() const { return (cpsr_ & kFlagC) != 0; }
  bool flagV() const { return (cpsr_ & kFlagV) != 0; }

  void setNz(uint32_t value);
  void setCarry(bool value);
  void setOverflow(bool value);
  bool conditionPassed(Condition condition) const;
  static AddResult addWithCarry(uint32_t lhs, uint32_t rhs, bool carryIn);

  using Read8 = std::function<uint8_t(uint32_t)>;
  using Read16 = std::function<uint16_t(uint32_t)>;
  using Read32 = std::function<uint32_t(uint32_t)>;
  using Write8 = std::function<void(uint32_t, uint8_t)>;
  using Write16 = std::function<void(uint32_t, uint16_t)>;
  using Write32 = std::function<void(uint32_t, uint32_t)>;

  // Attach bus operations. The CPU remains independent from a concrete GBA
  // bus; callers own mapping, wait states and open-bus policy.
  void setMemoryCallbacks(Read8 read8, Read32 read32, Write8 write8,
                          Write32 write32, Read16 read16 = {},
                          Write16 write16 = {});

  // Execute one supplied opcode. PC must contain its address. Fetch and
  // cycle accounting remain the responsibility of the machine scheduler.
  // Fetch and execute one opcode through the attached memory callbacks.
  void step();
  // Optional high-level software interrupt handler. Returning true means the
  // call was serviced (the handler owns any PC adjustment); false takes the
  // architectural SWI exception.
  using SoftwareInterrupt = std::function<bool(uint32_t comment)>;
  void setSoftwareInterruptHandler(SoftwareInterrupt handler) {
    softwareInterrupt_ = std::move(handler);
  }
  using InternalCycleCallback = std::function<void(unsigned)>;
  void setInternalCycleCallback(InternalCycleCallback callback) {
    internalCycleCallback_ = std::move(callback);
  }
  void setIrqLine(bool asserted) { irqLine_ = asserted; }
  void setFiqLine(bool asserted) { fiqLine_ = asserted; }
  bool irqLine() const { return irqLine_; }
  bool fiqLine() const { return fiqLine_; }
  unsigned lastStepCycles() const { return lastStepCycles_; }
  // True when this step redirected execution and discarded prefetched opcodes.
  bool lastStepFlushedPipeline() const { return lastStepFlushedPipeline_; }
  void executeArmInstruction(uint32_t instruction);
  void executeThumbInstruction(uint16_t instruction);

 private:
  static bool isValidMode(Mode mode);
  static std::size_t exceptionBankIndex(Mode mode);
  void saveCurrentBank();
  void loadBank(Mode mode);

  std::array<uint32_t, 16> registers_{};
  std::array<uint32_t, 7> userR8R14_{};
  std::array<uint32_t, 7> fiqR8R14_{};
  std::array<BankState, 5> exceptionBanks_{};
  uint32_t cpsr_ = static_cast<uint32_t>(Mode::kSupervisor);
  SoftwareInterrupt softwareInterrupt_{};
  Read8 read8_{};
  Read16 read16_{};
  Write16 write16_{};
  Read32 read32_{};
  Write8 write8_{};
  Write32 write32_{};
  unsigned lastStepCycles_ = 1;
  bool lastStepFlushedPipeline_ = false;
  InternalCycleCallback internalCycleCallback_{};
  bool irqLine_ = false;
  bool fiqLine_ = false;
  bool pendingAbortWritebackValid_ = false;
  std::size_t pendingAbortWritebackRegister_ = 0;
  uint32_t pendingAbortWritebackValue_ = 0;
  AbortInfo lastAbortInfo_{};
};

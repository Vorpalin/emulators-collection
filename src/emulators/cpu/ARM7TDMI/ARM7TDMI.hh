#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/**
 * @file ARM7TDMI.hh
 * @brief ARM7TDMI architectural state, banked registers and ALU primitives.
 *
 * The core models architectural state independently of instruction decoding
 * and bus timing. It is not yet a complete instruction interpreter.
 */
class ARM7TDMI {
 public:
  enum Register : std::size_t {
    kR0 = 0, kR1, kR2, kR3, kR4, kR5, kR6, kR7,
    kR8, kR9, kR10, kR11, kR12, kSp, kLr, kPc
  };

  enum class Mode : uint32_t {
    kUser = 0x10, kFiq = 0x11, kIrq = 0x12, kSupervisor = 0x13,
    kAbort = 0x17, kUndefined = 0x1B, kSystem = 0x1F
  };

  enum Condition : uint8_t {
    kEQ = 0x0, kNE = 0x1, kCS = 0x2, kCC = 0x3,
    kMI = 0x4, kPL = 0x5, kVS = 0x6, kVC = 0x7,
    kHI = 0x8, kLS = 0x9, kGE = 0xA, kLT = 0xB,
    kGT = 0xC, kLE = 0xD, kAL = 0xE, kNV = 0xF
  };

  static constexpr uint32_t kFlagN = 1u << 31;
  static constexpr uint32_t kFlagZ = 1u << 30;
  static constexpr uint32_t kFlagC = 1u << 29;
  static constexpr uint32_t kFlagV = 1u << 28;
  static constexpr uint32_t kFlagF = 1u << 6;
  static constexpr uint32_t kFlagI = 1u << 7;
  static constexpr uint32_t kFlagT = 1u << 5;
  static constexpr uint32_t kModeMask = 0x1Fu;

  struct AddResult {
    uint32_t value;
    bool carry;
    bool overflow;
  };

  ARM7TDMI();
  void reset();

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

  bool flagN() const { return (cpsr_ & kFlagN) != 0; }
  bool flagZ() const { return (cpsr_ & kFlagZ) != 0; }
  bool flagC() const { return (cpsr_ & kFlagC) != 0; }
  bool flagV() const { return (cpsr_ & kFlagV) != 0; }

  void setNz(uint32_t value);
  void setCarry(bool value);
  void setOverflow(bool value);
  bool conditionPassed(Condition condition) const;
  static AddResult addWithCarry(uint32_t lhs, uint32_t rhs, bool carryIn);

  // Execute one ARM-state data-processing instruction. reg(PC) must contain
  // the address of the instruction being executed; memory and cycle timing
  // are intentionally handled by later CPU/bus integration work.
  void executeArmInstruction(uint32_t instruction);

 private:
  struct ExceptionBank {
    std::array<uint32_t, 2> r13r14{};
    uint32_t spsr = 0;
  };

  static bool isValidMode(Mode mode);
  static std::size_t exceptionBankIndex(Mode mode);
  void saveCurrentBank();
  void loadBank(Mode mode);

  std::array<uint32_t, 16> registers_{};
  std::array<uint32_t, 7> userR8R14_{};
  std::array<uint32_t, 7> fiqR8R14_{};
  std::array<ExceptionBank, 5> exceptionBanks_{};
  uint32_t cpsr_ = static_cast<uint32_t>(Mode::kSupervisor);
};

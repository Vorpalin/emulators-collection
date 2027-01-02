#pragma once

#include <array>
#include <cstdint>

/// ARM946E-S architectural register file and exception-mode banking.
/// Instruction decoding/execution is intentionally implemented elsewhere.
class NDSARM9State {
 public:
  enum class Mode : uint8_t {
    User = 0x10, Fiq = 0x11, Irq = 0x12, Supervisor = 0x13,
    Abort = 0x17, Undefined = 0x1B, System = 0x1F
  };

  static constexpr uint32_t kFlagN = 1u << 31u;
  static constexpr uint32_t kFlagZ = 1u << 30u;
  static constexpr uint32_t kFlagC = 1u << 29u;
  static constexpr uint32_t kFlagV = 1u << 28u;
  static constexpr uint32_t kFlagI = 1u << 7u;
  static constexpr uint32_t kFlagF = 1u << 6u;
  static constexpr uint32_t kThumb = 1u << 5u;
  static constexpr uint32_t kModeMask = 0x1Fu;

  NDSARM9State();
  void reset();
  uint32_t reg(unsigned index) const;
  void setReg(unsigned index, uint32_t value);
  /// Access the User/System register bank without changing the current mode.
  uint32_t userReg(unsigned index) const;
  void setUserReg(unsigned index, uint32_t value);
  uint32_t cpsr() const { return cpsr_; }
  bool setCpsr(uint32_t value);
  Mode mode() const;
  uint32_t spsr() const;
  bool setSpsr(uint32_t value);

  void enterUndefined(uint32_t returnAddress);
  void enterSoftwareInterrupt(uint32_t returnAddress);
  void enterPrefetchAbort(uint32_t returnAddress);
  void enterDataAbort(uint32_t returnAddress);
  void enterIrq(uint32_t returnAddress);
  void enterFiq(uint32_t returnAddress);

 private:
  static bool validMode(uint32_t value);
  static int bankIndex(Mode mode);
  void switchMode(Mode next);
  void enterException(Mode target, uint32_t vector,
                      uint32_t returnAddress, bool maskFiq);

  std::array<uint32_t, 16> regs_{};
  std::array<uint32_t, 5> userR8R12_{};
  std::array<uint32_t, 5> fiqR8R12_{};
  std::array<std::array<uint32_t, 2>, 5> bankedR13R14_{};
  std::array<uint32_t, 2> userR13R14_{};
  std::array<uint32_t, 5> spsr_{};
  uint32_t cpsr_ = 0;
};

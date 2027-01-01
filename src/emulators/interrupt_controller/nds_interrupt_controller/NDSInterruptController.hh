#pragma once

#include <array>
#include <cstdint>

/// CPU-local Nintendo DS interrupt registers (IME, IE and IF).
/// IF is write-one-to-clear; pending requests are independent for ARM9/ARM7.
class NDSInterruptController {
 public:
  enum class Cpu : uint8_t { Arm9 = 0, Arm7 = 1 };
  static constexpr uint32_t kImeAddress = 0x04000208u;
  static constexpr uint32_t kIeAddress = 0x04000210u;
  static constexpr uint32_t kIfAddress = 0x04000214u;

  void reset();
  uint32_t ime(Cpu cpu) const;
  uint32_t ie(Cpu cpu) const;
  uint32_t flags(Cpu cpu) const;
  bool irqLine(Cpu cpu) const;

  void setIme(Cpu cpu, uint32_t value);
  void setIe(Cpu cpu, uint32_t value);
  void request(Cpu cpu, uint32_t mask);
  void acknowledge(Cpu cpu, uint32_t mask);

  uint32_t readRegister(Cpu cpu, uint32_t address) const;
  void writeRegister(Cpu cpu, uint32_t address, uint32_t value);

 private:
  struct Registers {
    uint32_t ime = 0;
    uint32_t ie = 0;
    uint32_t flags = 0;
  };
  std::array<Registers, 2> registers_{};
  static std::size_t index(Cpu cpu);
};

#include "emulators/cpu/ARM7TDMI/ARM7TDMI.hh"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {

void require(bool condition, const char* message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << '\n';
    std::exit(EXIT_FAILURE);
  }
}

void testResetAndRegisterFile() {
  ARM7TDMI cpu;
  require(cpu.mode() == ARM7TDMI::Mode::kSupervisor,
          "reset enters supervisor mode");
  require(!cpu.thumbState(), "reset starts in ARM state");
  for (std::size_t i = 0; i < 16; ++i) {
    require(cpu.reg(i) == 0, "reset clears registers");
  }

  cpu.setReg(ARM7TDMI::kR3, 0x12345678u);
  require(cpu.reg(ARM7TDMI::kR3) == 0x12345678u,
          "register write is observable");
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagT);
  require(cpu.mode() == ARM7TDMI::Mode::kSystem,
          "mode is decoded from CPSR");
  require(cpu.thumbState(), "Thumb bit is decoded from CPSR");

  cpu.reset();
  require(cpu.reg(ARM7TDMI::kR3) == 0,
          "reset clears previous register state");
}

void testRegisterBounds() {
  ARM7TDMI cpu;
  bool readThrew = false;
  bool writeThrew = false;
  try {
    (void)cpu.reg(16);
  } catch (const std::out_of_range&) {
    readThrew = true;
  }
  try {
    cpu.setReg(16, 0);
  } catch (const std::out_of_range&) {
    writeThrew = true;
  }
  require(readThrew && writeThrew, "invalid register indices are rejected");
}

void testBankedRegisters() {
  ARM7TDMI cpu;
  cpu.setReg(ARM7TDMI::kR8, 0x88u);
  cpu.setReg(ARM7TDMI::kR12, 0xCCu);
  cpu.setReg(ARM7TDMI::kSp, 0x1300u);
  cpu.setReg(ARM7TDMI::kLr, 0x13FFu);

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kFiq));
  require(cpu.reg(ARM7TDMI::kR8) == 0,
          "FIQ has a private R8-R14 register bank");
  cpu.setReg(ARM7TDMI::kR8, 0xF8u);
  cpu.setReg(ARM7TDMI::kSp, 0xF13u);
  cpu.setReg(ARM7TDMI::kLr, 0xF1Fu);

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  require(cpu.reg(ARM7TDMI::kR8) == 0x88u,
          "leaving FIQ restores the shared R8-R12 bank");
  require(cpu.reg(ARM7TDMI::kSp) == 0x1300u &&
          cpu.reg(ARM7TDMI::kLr) == 0x13FFu,
          "supervisor SP/LR survive a mode switch");

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kIrq));
  require(cpu.reg(ARM7TDMI::kSp) == 0 && cpu.reg(ARM7TDMI::kLr) == 0,
          "IRQ has a separate SP/LR bank");
  cpu.setReg(ARM7TDMI::kSp, 0x1200u);
  cpu.setReg(ARM7TDMI::kLr, 0x12FFu);

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kUser));
  require(cpu.reg(ARM7TDMI::kSp) == 0 && cpu.reg(ARM7TDMI::kLr) == 0,
          "user mode sees its own SP/LR bank");
  cpu.setReg(ARM7TDMI::kSp, 0x1000u);
  cpu.setReg(ARM7TDMI::kLr, 0x10FFu);

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
  require(cpu.reg(ARM7TDMI::kSp) == 0x1000u &&
          cpu.reg(ARM7TDMI::kLr) == 0x10FFu,
          "user and system modes share SP/LR");
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kIrq));
  require(cpu.reg(ARM7TDMI::kSp) == 0x1200u &&
          cpu.reg(ARM7TDMI::kLr) == 0x12FFu,
          "IRQ bank is preserved independently");
}

void testSavedProgramStatusRegisters() {
  ARM7TDMI cpu;
  require(cpu.hasSpsr(), "supervisor mode has an SPSR");
  cpu.setSpsr(0xA000001Fu);
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kIrq));
  require(cpu.spsr() == 0, "each exception mode has its own SPSR");
  cpu.setSpsr(0x60000010u);
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  require(cpu.spsr() == 0xA000001Fu,
          "supervisor SPSR is retained across mode switches");
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kUser));
  require(!cpu.hasSpsr(), "user mode does not have an SPSR");

  bool readThrew = false;
  bool writeThrew = false;
  try {
    (void)cpu.spsr();
  } catch (const std::logic_error&) {
    readThrew = true;
  }
  try {
    cpu.setSpsr(0);
  } catch (const std::logic_error&) {
    writeThrew = true;
  }
  require(readThrew && writeThrew,
          "SPSR access is rejected in user/system modes");

  bool invalidModeThrew = false;
  try {
    cpu.setCpsr(0x16u);
  } catch (const std::invalid_argument&) {
    invalidModeThrew = true;
  }
  require(invalidModeThrew, "invalid CPSR mode values are rejected");
}

void testFlagsAndConditions() {
  ARM7TDMI cpu;
  cpu.setNz(0);
  require(cpu.flagZ() && !cpu.flagN(), "zero result sets Z only");
  cpu.setNz(0x80000000u);
  require(cpu.flagN() && !cpu.flagZ(), "negative result sets N only");
  cpu.setCarry(true);
  cpu.setOverflow(true);

  require(cpu.conditionPassed(ARM7TDMI::kCS), "CS checks carry set");
  require(cpu.conditionPassed(ARM7TDMI::kHI), "HI checks C and !Z");
  require(!cpu.conditionPassed(ARM7TDMI::kLS), "LS is inverse of HI");
  require(cpu.conditionPassed(ARM7TDMI::kGE), "GE checks N equals V");
  require(!cpu.conditionPassed(ARM7TDMI::kLT), "LT checks N differs from V");
  require(cpu.conditionPassed(ARM7TDMI::kGT),
          "GT checks !Z and N equals V");
  require(cpu.conditionPassed(ARM7TDMI::kAL), "AL always passes");
  require(!cpu.conditionPassed(ARM7TDMI::kNV), "NV never passes");

  cpu.setOverflow(false);
  require(!cpu.conditionPassed(ARM7TDMI::kGE),
          "GE fails when N differs from V");
  require(cpu.conditionPassed(ARM7TDMI::kLT),
          "LT passes when N differs from V");
}

void testAddWithCarry() {
  const auto carry = ARM7TDMI::addWithCarry(
      std::numeric_limits<uint32_t>::max(), 0, true);
  require(carry.value == 0 && carry.carry && !carry.overflow,
          "unsigned carry is independent from signed overflow");

  const auto overflow = ARM7TDMI::addWithCarry(0x7FFFFFFFu, 0, true);
  require(overflow.value == 0x80000000u && !overflow.carry &&
              overflow.overflow,
          "signed overflow is detected");

  const auto ordinary = ARM7TDMI::addWithCarry(12, 30, false);
  require(ordinary.value == 42 && !ordinary.carry && !ordinary.overflow,
          "ordinary addition leaves carry and overflow clear");
}

}  // namespace

int main() {
  testResetAndRegisterFile();
  testRegisterBounds();
  testBankedRegisters();
  testSavedProgramStatusRegisters();
  testFlagsAndConditions();
  testAddWithCarry();
  std::cout << "ARM7TDMI architectural state tests passed\n";
  return EXIT_SUCCESS;
}

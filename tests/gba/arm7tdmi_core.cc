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

void testFlagsAndConditions() {
  ARM7TDMI cpu;
  cpu.setNz(0);
  require(cpu.flagZ() && !cpu.flagN(), "zero result sets Z only");
  cpu.setNz(0x80000000u);
  require(cpu.flagN() && !cpu.flagZ(), "negative result sets N only");
  cpu.setCarry(true);
  cpu.setOverflow(false);

  require(cpu.conditionPassed(ARM7TDMI::kCS), "CS checks carry set");
  require(cpu.conditionPassed(ARM7TDMI::kHI), "HI checks C and !Z");
  require(!cpu.conditionPassed(ARM7TDMI::kLS), "LS is inverse of HI");
  require(cpu.conditionPassed(ARM7TDMI::kGE), "GE checks N equals V");
  require(cpu.conditionPassed(ARM7TDMI::kGT),
          "GT checks !Z and N equals V");
  require(cpu.conditionPassed(ARM7TDMI::kAL), "AL always passes");
  require(!cpu.conditionPassed(ARM7TDMI::kNV), "NV never passes");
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
  testFlagsAndConditions();
  testAddWithCarry();
  std::cout << "ARM7TDMI architectural foundation tests passed\n";
  return EXIT_SUCCESS;
}

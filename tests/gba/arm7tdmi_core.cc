#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>

#include "emulators/cpu/ARM7TDMI/ARM7TDMI.hh"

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
  require((cpu.cpsr() & (ARM7TDMI::kFlagI | ARM7TDMI::kFlagF)) ==
              (ARM7TDMI::kFlagI | ARM7TDMI::kFlagF),
          "reset masks IRQ and FIQ");
  require(!cpu.thumbState(), "reset starts in ARM state");
  for (std::size_t i = 0; i < 16; ++i) {
    require(cpu.reg(i) == 0, "reset clears registers");
  }

  cpu.setReg(ARM7TDMI::kR3, 0x12345678u);
  require(cpu.reg(ARM7TDMI::kR3) == 0x12345678u,
          "register write is observable");
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagT);
  require(cpu.mode() == ARM7TDMI::Mode::kSystem, "mode is decoded from CPSR");
  require(cpu.thumbState(), "Thumb bit is decoded from CPSR");

  cpu.reset();
  require(cpu.reg(ARM7TDMI::kR3) == 0, "reset clears previous register state");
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
  require(
      cpu.reg(ARM7TDMI::kSp) == 0x1300u && cpu.reg(ARM7TDMI::kLr) == 0x13FFu,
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
  require(
      cpu.reg(ARM7TDMI::kSp) == 0x1000u && cpu.reg(ARM7TDMI::kLr) == 0x10FFu,
      "user and system modes share SP/LR");
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kIrq));
  require(
      cpu.reg(ARM7TDMI::kSp) == 0x1200u && cpu.reg(ARM7TDMI::kLr) == 0x12FFu,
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
  require(cpu.conditionPassed(ARM7TDMI::kGT), "GT checks !Z and N equals V");
  require(cpu.conditionPassed(ARM7TDMI::kAL), "AL always passes");
  require(!cpu.conditionPassed(ARM7TDMI::kNV), "NV never passes");

  cpu.setOverflow(false);
  require(!cpu.conditionPassed(ARM7TDMI::kGE),
          "GE fails when N differs from V");
  require(cpu.conditionPassed(ARM7TDMI::kLT),
          "LT passes when N differs from V");
}

void testExceptionEntryAndReturn() {
  ARM7TDMI cpu;
  const uint32_t originalStatus =
      static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) | ARM7TDMI::kFlagT |
      ARM7TDMI::kFlagN | ARM7TDMI::kFlagC;
  cpu.setCpsr(originalStatus);

  cpu.enterException(ARM7TDMI::Mode::kIrq, 0x18u, 0x08000105u);
  require(cpu.mode() == ARM7TDMI::Mode::kIrq, "IRQ entry switches to IRQ mode");
  require(!cpu.thumbState(), "exception entry switches to ARM state");
  require((cpu.cpsr() & ARM7TDMI::kFlagI) != 0, "IRQ entry masks further IRQs");
  require((cpu.cpsr() & ARM7TDMI::kFlagF) == 0,
          "IRQ entry preserves the FIQ mask");
  require(cpu.spsr() == originalStatus,
          "IRQ entry saves the previous CPSR in SPSR_irq");
  require(cpu.reg(ARM7TDMI::kLr) == 0x08000105u,
          "IRQ entry stores the supplied return address in LR_irq");
  require(cpu.reg(ARM7TDMI::kPc) == 0x18u,
          "IRQ entry jumps to the exception vector");

  cpu.returnFromException();
  require(cpu.cpsr() == originalStatus,
          "exception return restores the saved CPSR");
  require(cpu.mode() == ARM7TDMI::Mode::kSystem && cpu.thumbState(),
          "exception return restores the previous mode and instruction set");
  require(cpu.reg(ARM7TDMI::kPc) == 0x08000104u,
          "Thumb exception return aligns the restored PC");

  cpu.enterException(ARM7TDMI::Mode::kFiq, 0x1Cu, 0x08001009u);
  require((cpu.cpsr() & (ARM7TDMI::kFlagI | ARM7TDMI::kFlagF)) ==
              (ARM7TDMI::kFlagI | ARM7TDMI::kFlagF),
          "FIQ entry masks both IRQ and FIQ");
  require(cpu.spsr() == originalStatus,
          "FIQ entry saves the previous CPSR in SPSR_fiq");
  cpu.returnFromException();
  require(cpu.cpsr() == originalStatus,
          "FIQ exception return restores the previous CPSR");
  require(cpu.reg(ARM7TDMI::kPc) == 0x08001008u,
          "Thumb exception return aligns an odd or unaligned LR");

  // Abort vectors use distinct LR offsets and the canonical SUBS return
  // sequences must restore the pre-abort CPSR and resume the faulting PC.
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
  cpu.enterDataAbort(0x08002000u);
  require(cpu.mode() == ARM7TDMI::Mode::kAbort &&
              cpu.reg(ARM7TDMI::kPc) == 0x10u &&
              cpu.reg(ARM7TDMI::kLr) == 0x08002008u,
          "Data Abort records fault PC plus eight and enters vector 0x10");
  cpu.executeArmInstruction(0xE25EF008u); // SUBS pc,lr,#8
  require(cpu.mode() == ARM7TDMI::Mode::kSystem &&
              cpu.reg(ARM7TDMI::kPc) == 0x08002000u,
          "Data Abort return restores CPSR and retries the faulting instruction");

  cpu.enterPrefetchAbort(0x08002100u);
  require(cpu.mode() == ARM7TDMI::Mode::kAbort &&
              cpu.reg(ARM7TDMI::kPc) == 0x0Cu &&
              cpu.reg(ARM7TDMI::kLr) == 0x08002104u,
          "Prefetch Abort records fault PC plus four and enters vector 0x0C");
  cpu.executeArmInstruction(0xE25EF004u); // SUBS pc,lr,#4
  require(cpu.mode() == ARM7TDMI::Mode::kSystem &&
              cpu.reg(ARM7TDMI::kPc) == 0x08002100u,
          "Prefetch Abort return restores CPSR and retries the faulting fetch");

  bool invalidTargetThrew = false;
  try {
    cpu.enterException(ARM7TDMI::Mode::kUser, 0, 0);
  } catch (const std::invalid_argument&) {
    invalidTargetThrew = true;
  }
  require(invalidTargetThrew, "user mode cannot be an exception target");

  bool invalidModeThrew = false;
  try {
    cpu.enterException(static_cast<ARM7TDMI::Mode>(0x16u), 0, 0);
  } catch (const std::invalid_argument&) {
    invalidModeThrew = true;
  }
  require(invalidModeThrew, "invalid modes cannot be exception targets");
}

void testArmDataProcessing() {
  ARM7TDMI cpu;
  cpu.setReg(ARM7TDMI::kPc, 0x08000000u);

  cpu.executeArmInstruction(0xE3A0002Au);  // MOV r0, #42
  require(cpu.reg(0) == 42u, "MOV immediate writes its destination");
  require(cpu.reg(ARM7TDMI::kPc) == 0x08000004u,
          "ordinary ARM instructions advance PC by four");

  cpu.executeArmInstruction(0xE2801008u);  // ADD r1, r0, #8
  require(cpu.reg(1) == 50u, "ADD immediate computes the result");

  cpu.executeArmInstruction(0xE3510032u);  // CMP r1, #50
  require(cpu.reg(1) == 50u, "CMP does not overwrite its source register");
  require(cpu.flagZ() && cpu.flagC(),
          "CMP updates zero and no-borrow carry flags");

  cpu.executeArmInstruction(0x03A02001u);  // MOVEQ r2, #1
  require(cpu.reg(2) == 1u, "a passing condition executes the instruction");
  cpu.executeArmInstruction(0x13A03001u);  // MOVNE r3, #1
  require(cpu.reg(3) == 0u,
          "a failed condition skips the instruction without side effects");

  cpu.executeArmInstruction(0xE1A04100u);  // MOV r4, r0, LSL #2
  require(cpu.reg(4) == 168u, "barrel shifter supports immediate LSL");

  cpu.setReg(7, 2u);
  cpu.setCarry(true);
  cpu.executeArmInstruction(0xE1B06067u);  // MOVS r6, r7, RRX
  require(cpu.reg(6) == 0x80000001u, "RRX shifts the old carry into bit 31");
  require(!cpu.flagC(), "RRX reports the shifted-out bit as carry");

  cpu.setReg(0, 0x80000000u);
  cpu.executeArmInstruction(0xE1B05020u);  // MOVS r5, r0, LSR #32
  require(cpu.reg(5) == 0u && cpu.flagC(),
          "LSR #32 returns zero and the original sign bit as carry");

  cpu.setReg(0, 0x80000000u);
  cpu.executeArmInstruction(0xE1B05040u);  // MOVS r5, r0, ASR #32
  require(cpu.reg(5) == 0xFFFFFFFFu && cpu.flagC(),
          "ASR #32 sign-extends and reports the sign as carry");

  cpu.setReg(0, 0x80000000u);
  cpu.setReg(1, 1u);
  cpu.executeArmInstruction(0xE0902001u);  // ADDS r2, r0, r1
  require(cpu.reg(2) == 0x80000001u && cpu.flagN() && !cpu.flagV(),
          "ADDS updates N and signed overflow independently");

  cpu.setReg(0, 0x80000000u);
  cpu.executeArmInstruction(0xE0901000u);  // ADDS r1, r0, r0
  require(cpu.reg(1) == 0u && cpu.flagZ() && cpu.flagC() && cpu.flagV(),
          "ADDS detects zero, unsigned carry and signed overflow");

  // Branch offsets are sign-extended and relative to the pipelined PC.
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  cpu.setReg(ARM7TDMI::kPc, 0x08001000u);
  cpu.executeArmInstruction(0xEA000001u);  // B +4
  require(cpu.reg(ARM7TDMI::kPc) == 0x0800100Cu,
          "B branches relative to the ARM pipeline PC");

  cpu.setReg(ARM7TDMI::kPc, 0x08002000u);
  cpu.executeArmInstruction(0xEB000001u);  // BL +4
  require(cpu.reg(ARM7TDMI::kPc) == 0x0800200Cu,
          "BL branches relative to the ARM pipeline PC");
  require(cpu.reg(ARM7TDMI::kLr) == 0x08002004u,
          "BL stores the sequential return address in LR");

  cpu.setReg(ARM7TDMI::kPc, 0x08003000u);
  cpu.executeArmInstruction(0xEAFFFFFEu);  // B -8
  require(cpu.reg(ARM7TDMI::kPc) == 0x08003000u,
          "B sign-extends negative branch displacements");

  bool thumbStateRejected = false;
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagT);
  try {
    cpu.executeArmInstruction(0xE3A00001u);
  } catch (const std::logic_error&) {
    thumbStateRejected = true;
  }
  require(thumbStateRejected,
          "ARM instruction execution is rejected in Thumb state");
}

void testArmMultiply() {
  ARM7TDMI cpu;
  cpu.setReg(ARM7TDMI::kPc, 0x08004000u);
  cpu.setReg(1, 7u);
  cpu.setReg(2, 6u);
  cpu.executeArmInstruction(0xE0000291u);  // MUL r0, r1, r2
  require(cpu.reg(0) == 42u, "MUL computes a 32-bit product");
  require(cpu.reg(ARM7TDMI::kPc) == 0x08004004u,
          "MUL advances the ARM program counter");
  cpu.setReg(4, 5u);
  cpu.executeArmInstruction(0xE0234291u);  // MLA r3, r1, r2, r4
  require(cpu.reg(3) == 47u, "MLA adds the accumulator to the product");
  cpu.setCarry(true);
  cpu.setOverflow(true);
  cpu.executeArmInstruction(0xE0150291u);  // MULS r5, r1, r2
  require(cpu.reg(5) == 42u && !cpu.flagN() && !cpu.flagZ(),
          "MULS updates the N and Z flags from its result");
  require(cpu.flagC() && cpu.flagV(),
          "MULS preserves the carry and overflow flags");
  cpu.setReg(1, 0xFFFFFFFFu);
  cpu.setReg(2, 2u);
  cpu.executeArmInstruction(0xE0000291u);
  require(cpu.reg(0) == 0xFFFFFFFEu,
          "MUL keeps the low 32 bits of the product");
  cpu.setReg(2, 0xFFFFFFFFu);
  cpu.setReg(3, 2u);
  cpu.executeArmInstruction(0xE0810392u);  // UMULL r0,r1,r2,r3
  require(cpu.reg(0) == 0xFFFFFFFEu && cpu.reg(1) == 1u,
          "UMULL writes the full 64-bit product to RdHi:RdLo");

  // ARM7TDMI long multiplies use one more internal cycle than MUL/MLA.
  // Unsigned early termination accepts only zero extension; signed forms
  // also terminate early on sign extension of ones.
  {
    ARM7TDMI timed;
    uint32_t opcode = 0xE0810392u; // UMULL r0,r1,r2,r3
    unsigned internalCycles = 0;
    timed.setMemoryCallbacks(
        [](uint32_t) { return uint8_t{0}; },
        [&opcode](uint32_t) { return opcode; },
        [](uint32_t, uint8_t) {},
        [](uint32_t, uint32_t) {});
    timed.setInternalCycleCallback(
        [&internalCycles](unsigned cycles) { internalCycles += cycles; });
    timed.setReg(ARM7TDMI::kPc, 0x08005100u);
    timed.setReg(2, 2u);
    timed.setReg(3, 0xFFFFFFFFu);
    timed.step();
    require(internalCycles == 5u,
            "UMULL uses four multiplier cycles plus its long-result cycle");

    timed.reset();
    internalCycles = 0;
    opcode = 0xE0C10392u; // SMULL r0,r1,r2,r3
    timed.setReg(ARM7TDMI::kPc, 0x08005100u);
    timed.setReg(2, 2u);
    timed.setReg(3, 0xFFFFFFFFu);
    timed.step();
    require(internalCycles == 2u,
            "SMULL sign-extends -1 and terminates after one plus one cycle");

    timed.reset();
    internalCycles = 0;
    opcode = 0xE0A10392u; // UMLAL r0,r1,r2,r3
    timed.setReg(ARM7TDMI::kPc, 0x08005100u);
    timed.setReg(2, 2u);
    timed.setReg(3, 0xFFFFFFFFu);
    timed.step();
    require(internalCycles == 6u,
            "UMLAL adds the accumulator cycle to unsigned long multiply");
  }
  cpu.setReg(ARM7TDMI::kPc, 0x08005000u);
  cpu.executeArmInstruction(0x00000291u);  // EQ MUL, Z is clear
  require(cpu.reg(ARM7TDMI::kPc) == 0x08005004u && cpu.reg(0) == 0xFFFFFFFEu,
          "a failed multiply condition skips the operation");
  cpu.executeArmInstruction(0xE00F0291u);  // MUL pc, r1, r2
  require(cpu.reg(ARM7TDMI::kPc) == 0x04u,
          "MUL with PC as destination traps as undefined");

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  cpu.setReg(ARM7TDMI::kPc, 0x08005200u);
  cpu.executeArmInstruction(0xE0010291u); // MUL r1,r1,r2 (Rd == Rm)
  require(cpu.mode() == ARM7TDMI::Mode::kUndefined &&
              cpu.reg(ARM7TDMI::kPc) == 0x04u,
          "MUL rejects the architecturally prohibited Rd == Rm alias");

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  cpu.setReg(ARM7TDMI::kPc, 0x08005220u);
  cpu.executeArmInstruction(0xE0820392u); // UMULL r0,r2,r2,r3
  require(cpu.mode() == ARM7TDMI::Mode::kUndefined &&
              cpu.reg(ARM7TDMI::kPc) == 0x04u,
          "long multiply rejects RdHi == Rm");

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  cpu.setReg(ARM7TDMI::kPc, 0x08005240u);
  cpu.executeArmInstruction(0xE0812392u); // UMULL r2,r1,r2,r3
  require(cpu.mode() == ARM7TDMI::Mode::kUndefined &&
              cpu.reg(ARM7TDMI::kPc) == 0x04u,
          "long multiply rejects RdLo == Rm");
}

void testArmLoadStore() {
  ARM7TDMI cpu;
  std::array<uint8_t, 256> memory{};
  cpu.setMemoryCallbacks(
      [&](uint32_t address) { return memory.at(address); },
      [&](uint32_t address) {
        const uint32_t a = address & 0xFFu;
        return static_cast<uint32_t>(memory[a]) |
               (static_cast<uint32_t>(memory[(a + 1u) & 0xFFu]) << 8u) |
               (static_cast<uint32_t>(memory[(a + 2u) & 0xFFu]) << 16u) |
               (static_cast<uint32_t>(memory[(a + 3u) & 0xFFu]) << 24u);
      },
      [&](uint32_t address, uint8_t value) { memory.at(address) = value; },
      [&](uint32_t address, uint32_t value) {
        for (unsigned i = 0; i < 4; ++i)
          memory[(address + i) & 0xFFu] =
              static_cast<uint8_t>(value >> (i * 8u));
      });
  cpu.setReg(ARM7TDMI::kPc, 0x08006000u);
  cpu.setReg(1, 0x20u);
  cpu.setReg(2, 0x12345678u);
  cpu.executeArmInstruction(0xE5812004u);  // STR r2, [r1, #4]
  require(memory[0x24] == 0x78 && memory[0x25] == 0x56 &&
              memory[0x26] == 0x34 && memory[0x27] == 0x12,
          "STR stores a word in little-endian order");
  cpu.executeArmInstruction(0xE5913004u);  // LDR r3, [r1, #4]
  require(cpu.reg(3) == 0x12345678u, "LDR reads a word from memory");
  cpu.setReg(2, 0xABu);
  cpu.executeArmInstruction(0xE5C12000u);  // STRB r2, [r1]
  cpu.executeArmInstruction(0xE5D14000u);  // LDRB r4, [r1]
  require(cpu.reg(4) == 0xABu, "LDRB and STRB transfer one byte");
  cpu.setReg(1, 0x24u);
  cpu.setReg(ARM7TDMI::kPc, 0x08006010u);
  cpu.executeArmInstruction(0xE4915004u);  // LDR r5, [r1], #4
  require(cpu.reg(5) == 0x12345678u && cpu.reg(1) == 0x28u,
          "post-indexed LDR writes back the adjusted base");

  cpu.setReg(1, 0x20u);
  cpu.setReg(2, 0xCAFEBABEu);
  memory[0x20] = 0x11;
  memory[0x21] = 0x22;
  memory[0x22] = 0x33;
  memory[0x23] = 0x44;
  cpu.executeArmInstruction(0xE1013092u);  // SWP r3,r2,[r1]
  require(
      cpu.reg(3) == 0x44332211u && memory[0x20] == 0xBE && memory[0x21] == 0xBA,
      "SWP atomically exchanges a word with memory");

  bool missingBusRejected = false;
  try {
    ARM7TDMI noBus;
    noBus.executeArmInstruction(0xE5900000u);
  } catch (const std::logic_error&) {
    missingBusRejected = true;
  }
  require(missingBusRejected, "memory opcodes require an attached bus");
}

void testThumbExecution() {
  // Thumb LDRH/STRH also require an even effective address.
  {
    ARM7TDMI alignmentCpu;
    alignmentCpu.setMemoryCallbacks(
        [](uint32_t) { return uint8_t{0}; },
        [](uint32_t) { return uint32_t{0}; },
        [](uint32_t, uint8_t) {},
        [](uint32_t, uint32_t) {});
    alignmentCpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
                         ARM7TDMI::kFlagT);
    alignmentCpu.setReg(ARM7TDMI::kPc, 0x08006000u);
    alignmentCpu.setReg(1, 0x41u);
    alignmentCpu.executeThumbInstruction(0x8808u); // LDRH r0,[r1,#0]
    require(alignmentCpu.mode() == ARM7TDMI::Mode::kUndefined &&
                !alignmentCpu.thumbState() &&
                alignmentCpu.reg(ARM7TDMI::kPc) == 0x04u,
            "odd Thumb LDRH traps instead of silently aligning down");
  }
  {
    ARM7TDMI alignmentCpu;
    alignmentCpu.setMemoryCallbacks(
        [](uint32_t) { return uint8_t{0}; },
        [](uint32_t) { return uint32_t{0}; },
        [](uint32_t, uint8_t) {},
        [](uint32_t, uint32_t) {});
    alignmentCpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
                         ARM7TDMI::kFlagT);
    alignmentCpu.setReg(ARM7TDMI::kPc, 0x08006020u);
    alignmentCpu.setReg(1, 0x41u);
    alignmentCpu.executeThumbInstruction(0x8008u); // STRH r0,[r1,#0]
    require(alignmentCpu.mode() == ARM7TDMI::Mode::kUndefined &&
                !alignmentCpu.thumbState(),
            "odd Thumb STRH traps as an unpredictable alignment case");
  }
  ARM7TDMI cpu;
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagT);
  cpu.setReg(ARM7TDMI::kPc, 0x08007000u);
  cpu.executeThumbInstruction(0x202Au);  // MOV r0, #42
  require(cpu.reg(0) == 42u, "Thumb MOV immediate writes its destination");
  cpu.executeThumbInstruction(0x212Au);  // MOV r1, #42
  cpu.executeThumbInstruction(0x3108u);  // ADD r1, #8
  require(cpu.reg(1) == 50u, "Thumb ADD immediate updates its destination");
  cpu.executeThumbInstruction(0x2932u);  // CMP r1, #50
  require(cpu.flagZ(), "Thumb CMP updates condition flags");
  cpu.setReg(ARM7TDMI::kPc, 0x08007100u);
  cpu.executeThumbInstruction(0xD001u);  // BEQ +2
  require(cpu.reg(ARM7TDMI::kPc) == 0x08007106u,
          "Thumb conditional branch uses the pipelined PC");
  cpu.setReg(ARM7TDMI::kPc, 0x08007200u);
  cpu.executeThumbInstruction(0xD101u);  // BNE +2, not taken
  require(cpu.reg(ARM7TDMI::kPc) == 0x08007202u,
          "failed Thumb conditional branch advances sequentially");

  bool armStateRejected = false;
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
  try {
    cpu.executeThumbInstruction(0x2001u);
  } catch (const std::logic_error&) {
    armStateRejected = true;
  }
  require(armStateRejected, "Thumb execution is rejected in ARM state");
}

void testArmSystemInstructions() {
  ARM7TDMI cpu;
  cpu.setReg(ARM7TDMI::kPc, 0x08008000u);
  cpu.setReg(
      0, ARM7TDMI::kFlagN | static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  cpu.executeArmInstruction(0xE128F000u);  // MSR CPSR_f, r0
  require(cpu.flagN(), "MSR CPSR_f updates selected condition flags");
  cpu.executeArmInstruction(0xE10F1000u);  // MRS r1, CPSR
  require(cpu.reg(1) == cpu.cpsr(), "MRS reads CPSR into a general register");
  cpu.executeArmInstruction(0xEF000000u);  // SWI
  require(
      cpu.mode() == ARM7TDMI::Mode::kSupervisor && cpu.reg(ARM7TDMI::kPc) == 8u,
      "ARM SWI enters Supervisor mode at vector 0x08");
  require(cpu.reg(ARM7TDMI::kLr) == 0x0800800Cu,
          "ARM SWI stores the sequential return address in LR");

  // MSR CPSR_c must not force a change to the ARM7TDMI T state bit.
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  cpu.setReg(ARM7TDMI::kPc, 0x08008100u);
  cpu.setReg(0, ARM7TDMI::kFlagT);
  cpu.executeArmInstruction(0xE121F000u); // MSR CPSR_c, r0
  require(cpu.mode() == ARM7TDMI::Mode::kUndefined &&
              !cpu.thumbState() && cpu.reg(ARM7TDMI::kPc) == 0x04u,
          "MSR CPSR_c cannot switch ARM7TDMI execution state");

  cpu.setMemoryCallbacks(
      [](uint32_t) { return uint8_t{0}; },
      [](uint32_t) { return uint32_t{0}; },
      [](uint32_t, uint8_t) {},
      [](uint32_t, uint32_t) {});
  // ARM7TDMI halfword transfers require halfword alignment. Odd addresses
  // are architecturally Unpredictable; this core traps deterministically.
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  cpu.setReg(ARM7TDMI::kPc, 0x08004F00u);
  cpu.setReg(1, 0x41u);
  cpu.executeArmInstruction(0xE1D100B0u); // LDRH r0,[r1]
  require(cpu.mode() == ARM7TDMI::Mode::kUndefined &&
              cpu.reg(ARM7TDMI::kPc) == 0x04u,
          "odd ARM LDRH traps as an unpredictable alignment case");

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  cpu.setReg(ARM7TDMI::kPc, 0x08004F20u);
  cpu.setReg(1, 0x41u);
  cpu.executeArmInstruction(0xE1D100F0u); // LDRSH r0,[r1]
  require(cpu.mode() == ARM7TDMI::Mode::kUndefined,
          "odd ARM LDRSH does not silently become LDRSB");

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  cpu.setReg(ARM7TDMI::kPc, 0x08004F40u);
  cpu.setReg(1, 0x41u);
  cpu.executeArmInstruction(0xE1C100B0u); // STRH r0,[r1]
  require(cpu.mode() == ARM7TDMI::Mode::kUndefined,
          "odd ARM STRH traps as an unpredictable alignment case");

  uint16_t storedPcHalfword = 0;
  cpu.setMemoryCallbacks(
      [](uint32_t) { return uint8_t{0}; },
      [](uint32_t) { return uint32_t{0}; },
      [](uint32_t, uint8_t) {},
      [](uint32_t, uint32_t) {},
      [](uint32_t) { return uint16_t{0}; },
      [&storedPcHalfword](uint32_t, uint16_t value) {
        storedPcHalfword = value;
      });
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  cpu.setReg(ARM7TDMI::kPc, 0x08004F60u);
  cpu.setReg(1, 0x40u);
  cpu.executeArmInstruction(0xE1C1F0B0u); // STRH pc,[r1]
  require(storedPcHalfword == 0x4F6Cu,
          "STRH pc stores instruction address plus twelve");
}

void testArmBlockTransfers() {
  ARM7TDMI cpu;
  std::array<uint32_t, 64> memory{};
  cpu.setMemoryCallbacks(
      [&](uint32_t a) {
        return static_cast<uint8_t>(memory.at(a / 4u) >> (8u * (a & 3u)));
      },
      [&](uint32_t a) { return memory.at(a / 4u); },
      [&](uint32_t a, uint8_t v) {
        auto& w = memory.at(a / 4u);
        const uint32_t shift = 8u * (a & 3u);
        w = (w & ~(0xFFu << shift)) | (static_cast<uint32_t>(v) << shift);
      },
      [&](uint32_t a, uint32_t v) { memory.at(a / 4u) = v; });
  cpu.setReg(0, 0x40u);
  cpu.setReg(1, 0x11111111u);
  cpu.setReg(2, 0x22222222u);
  cpu.executeArmInstruction(0xE8A00006u);  // STMIA r0!, {r1,r2}
  require(memory[16] == 0x11111111u && memory[17] == 0x22222222u &&
              cpu.reg(0) == 0x48u,
          "STMIA stores an ascending register list and writes back base");
  cpu.setReg(1, 0);
  cpu.setReg(2, 0);
  cpu.setReg(0, 0x40u);
  cpu.executeArmInstruction(0xE8B00006u);  // LDMIA r0!, {r1,r2}
  require(cpu.reg(1) == 0x11111111u && cpu.reg(2) == 0x22222222u &&
              cpu.reg(0) == 0x48u,
          "LDMIA restores an ascending register list and writes back base");
}

void testUserBankBlockTransfers() {
  ARM7TDMI cpu;
  std::array<uint32_t, 64> memory{};
  cpu.setMemoryCallbacks(
      [&](uint32_t a) { return memory.at(a / 4u); },
      [&](uint32_t a) { return memory.at(a / 4u); },
      [&](uint32_t a, uint8_t v) {
        auto& word = memory.at(a / 4u);
        const uint32_t shift = 8u * (a & 3u);
        word = (word & ~(0xFFu << shift)) | (static_cast<uint32_t>(v) << shift);
      },
      [&](uint32_t a, uint32_t v) { memory.at(a / 4u) = v; });

  // FIQ has private R8-R14; STM^ must read the user bank, not FIQ registers.
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
  cpu.setReg(8, 0x88888888u);
  cpu.setReg(13, 0x13131313u);
  cpu.setReg(14, 0x14141414u);
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kFiq));
  cpu.setReg(8, 0xF8F8F8F8u);
  cpu.setReg(13, 0xF3F3F3F3u);
  cpu.setReg(14, 0xF4F4F4F4u);
  cpu.setReg(0, 0x40u);
  cpu.executeArmInstruction(0xE8C04100u);  // STMIA r0, {r8,r14}^
  require(memory[16] == 0x88888888u && memory[17] == 0x14141414u,
          "STM^ stores user-bank registers while in FIQ mode");

  memory[20] = 0xA8A8A8A8u;
  memory[21] = 0xADADADADu;
  cpu.setReg(0, 0x50u);
  cpu.executeArmInstruction(0xE8D04100u);  // LDMIA r0, {r8,r14}^
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
  require(cpu.reg(8) == 0xA8A8A8A8u && cpu.reg(14) == 0xADADADADu,
          "LDM^ loads user-bank registers while in FIQ mode");
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kFiq));
  require(cpu.reg(8) == 0xF8F8F8F8u && cpu.reg(14) == 0xF4F4F4F4u,
          "user-bank block transfers preserve the active FIQ bank");

  // In IRQ mode R8-R12 are shared, while user R13/R14 are banked.
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kIrq));
  cpu.setReg(13, 0xEEEEEEEEu);
  cpu.setReg(0, 0x60u);
  cpu.executeArmInstruction(0xE8C06000u);  // STMIA r0, {r13,r14}^
  require(memory[24] == 0x13131313u && memory[25] == 0xADADADADu,
          "STM^ selects the user SP/LR from IRQ mode");
}

void testThumbStackAndHighRegisters() {
  ARM7TDMI cpu;
  std::array<uint8_t, 256> memory{};
  cpu.setMemoryCallbacks(
      [&](uint32_t a) { return memory.at(a); },
      [&](uint32_t a) {
        return static_cast<uint32_t>(memory.at(a)) |
               (static_cast<uint32_t>(memory.at(a + 1u)) << 8u) |
               (static_cast<uint32_t>(memory.at(a + 2u)) << 16u) |
               (static_cast<uint32_t>(memory.at(a + 3u)) << 24u);
      },
      [&](uint32_t a, uint8_t v) { memory.at(a) = v; },
      [&](uint32_t a, uint32_t v) {
        for (uint32_t i = 0; i < 4; i++)
          memory.at(a + i) = static_cast<uint8_t>(v >> (8u * i));
      });
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagT);
  cpu.setReg(ARM7TDMI::kPc, 0x08009000u);
  cpu.setReg(ARM7TDMI::kSp, 0x80u);
  cpu.setReg(0, 0x12345678u);
  cpu.executeThumbInstruction(0xB401u);  // PUSH {r0}
  require(cpu.reg(ARM7TDMI::kSp) == 0x7Cu, "Thumb PUSH decrements SP");
  cpu.setReg(0, 0);
  cpu.executeThumbInstruction(0xBC01u);  // POP {r0}
  require(cpu.reg(0) == 0x12345678u && cpu.reg(ARM7TDMI::kSp) == 0x80u,
          "Thumb POP restores a low register and increments SP");
  cpu.setReg(0, 0x40u);
  cpu.setReg(1, 0x11111111u);
  cpu.setReg(2, 0x22222222u);
  cpu.executeThumbInstruction(0xC006u);  // STMIA r0!, {r1,r2}
  require(cpu.reg(0) == 0x48u, "Thumb STMIA writes back the base register");
  cpu.setReg(1, 0);
  cpu.setReg(2, 0);
  cpu.setReg(0, 0x40u);
  cpu.executeThumbInstruction(0xC806u);  // LDMIA r0!, {r1,r2}
  require(cpu.reg(1) == 0x11111111u && cpu.reg(2) == 0x22222222u &&
              cpu.reg(0) == 0x48u,
          "Thumb LDMIA restores a register list and writes back base");
  // High-register MOV r8,r0 and BX r8.
  cpu.setReg(0, 0x0800A001u);
  cpu.executeThumbInstruction(0x4680u);  // MOV r8,r0
  require(cpu.reg(8) == 0x0800A001u,
          "Thumb high-register MOV addresses R8-R15");
  cpu.executeThumbInstruction(0x4740u);  // BX r8
  require(cpu.thumbState() && cpu.reg(ARM7TDMI::kPc) == 0x0800A000u,
          "Thumb BX branches and preserves Thumb state for an odd target");
}

void testOddThumbHalfwordTransferIsUndefined() {
  ARM7TDMI cpu;
  unsigned dataReads = 0;
  cpu.setMemoryCallbacks(
      [](uint32_t) { return uint8_t{0}; },
      [](uint32_t) { return uint32_t{0}; },
      [](uint32_t, uint8_t) {},
      [](uint32_t, uint32_t) {},
      [&](uint32_t address) {
        if (address == 0x200u) ++dataReads;
        return uint16_t{0xBEEFu};
      });
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagT);
  cpu.setReg(ARM7TDMI::kPc, 0x08000000u);
  cpu.setReg(0, 0xA5A5A5A5u);
  cpu.setReg(1, 0x201u);
  cpu.executeThumbInstruction(0x8808u); // LDRH r0,[r1,#0]
  require(cpu.mode() == ARM7TDMI::Mode::kUndefined &&
              cpu.reg(ARM7TDMI::kPc) == 0x04u &&
              cpu.reg(0) == 0xA5A5A5A5u && dataReads == 0u,
          "odd Thumb LDRH traps before issuing a data bus access");
}

void testMemoryAbortSignals() {
  constexpr uint32_t instructionAddress = 0x08001000u;
  {
    ARM7TDMI cpu;
    constexpr uint32_t opcode = 0xE6910002u; // LDR r0,[r1],r2
    cpu.setMemoryCallbacks(
        [](uint32_t) { return uint8_t{0}; },
        [=](uint32_t address) -> uint32_t {
          if (address == instructionAddress) return opcode;
          if (address == 0x200u)
            throw ARM7TDMI::MemoryAccessFault(address, false, false);
          return 0u;
        },
        [](uint32_t, uint8_t) {},
        [](uint32_t, uint32_t) {});
    cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
    cpu.setReg(ARM7TDMI::kPc, instructionAddress);
    cpu.setReg(0, 0xDEADBEEFu);
    cpu.setReg(1, 0x200u);
    cpu.setReg(2, 4u);
    cpu.step();
    require(cpu.mode() == ARM7TDMI::Mode::kAbort &&
                cpu.reg(ARM7TDMI::kPc) == 0x10u &&
                cpu.reg(ARM7TDMI::kLr) == instructionAddress + 8u,
            "data access fault enters ARM7 Data Abort with LR=PC+8");
    require(cpu.reg(1) == 0x204u && cpu.reg(0) == 0xDEADBEEFu,
            "single post-index LDR applies base writeback but suppresses Rd");
    const auto abort = cpu.lastAbortInfo();
    require(abort.valid && abort.address == 0x200u &&
                !abort.instructionFetch && !abort.write,
            "ARM7 Data Abort retains the faulting data access details");
  }
  {
    ARM7TDMI cpu;
    constexpr uint32_t opcode = 0xE8B00006u; // LDMIA r0!,{r1,r2}
    cpu.setMemoryCallbacks(
        [](uint32_t) { return uint8_t{0}; },
        [=](uint32_t address) -> uint32_t {
          if (address == instructionAddress) return opcode;
          if (address == 0x300u) return 0xAABBCCDDu;
          if (address == 0x304u)
            throw ARM7TDMI::MemoryAccessFault(address, false, false);
          return 0u;
        },
        [](uint32_t, uint8_t) {},
        [](uint32_t, uint32_t) {});
    cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
    cpu.setReg(ARM7TDMI::kPc, instructionAddress);
    cpu.setReg(0, 0x300u);
    cpu.setReg(1, 0x11111111u);
    cpu.setReg(2, 0x22222222u);
    cpu.step();
    require(cpu.mode() == ARM7TDMI::Mode::kAbort &&
                cpu.reg(0) == 0x308u,
            "aborted ARM LDM applies the full base writeback");
    require(cpu.reg(1) == 0xAABBCCDDu &&
                cpu.reg(2) == 0x22222222u,
            "aborted ARM LDM keeps earlier loads and suppresses later loads");
  }
  {
    ARM7TDMI cpu;
    constexpr uint32_t opcode = 0xE8900003u; // LDMIA r0,{r0,r1}
    cpu.setMemoryCallbacks(
        [](uint32_t) { return uint8_t{0}; },
        [=](uint32_t address) -> uint32_t {
          if (address == instructionAddress) return opcode;
          if (address == 0x380u) return 0xDEADBEEFu;
          if (address == 0x384u)
            throw ARM7TDMI::MemoryAccessFault(address, false, false);
          return 0u;
        },
        [](uint32_t, uint8_t) {},
        [](uint32_t, uint32_t) {});
    cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
    cpu.setReg(ARM7TDMI::kPc, instructionAddress);
    cpu.setReg(0, 0x380u);
    cpu.setReg(1, 0x11111111u);
    cpu.step();
    require(cpu.mode() == ARM7TDMI::Mode::kAbort &&
                cpu.reg(0) == 0x388u &&
                cpu.reg(1) == 0x11111111u,
            "aborted ARM LDM restores the modified base even when Rn is loaded");
  }
  {
    ARM7TDMI cpu;
    uint32_t firstStoreAddress = 0;
    uint32_t lastStoreAddress = 0;
    unsigned successfulStores = 0;
    cpu.setMemoryCallbacks(
        [](uint32_t) { return uint8_t{0}; },
        [=](uint32_t address) -> uint32_t {
          if (address == instructionAddress) return 0xE8A0000Eu; // STMIA r0!,{r1-r3}
          return 0u;
        },
        [](uint32_t, uint8_t) {},
        [&](uint32_t address, uint32_t) {
          if (address == 0x404u)
            throw ARM7TDMI::MemoryAccessFault(address, false, true);
          if (successfulStores++ == 0) firstStoreAddress = address;
          lastStoreAddress = address;
        });
    cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
    cpu.setReg(ARM7TDMI::kPc, instructionAddress);
    cpu.setReg(0, 0x400u);
    cpu.setReg(1, 0x11u);
    cpu.setReg(2, 0x22u);
    cpu.setReg(3, 0x33u);
    cpu.step();
    require(cpu.mode() == ARM7TDMI::Mode::kAbort &&
                cpu.reg(0) == 0x40Cu,
            "aborted ARM STM completes with the full base writeback");
    require(successfulStores == 2u && firstStoreAddress == 0x400u &&
                lastStoreAddress == 0x408u,
            "ARM STM continues later stores after the first abort");
    require(cpu.lastAbortInfo().write &&
                cpu.lastAbortInfo().address == 0x404u,
            "ARM STM records the failed write address");
  }
  {
    ARM7TDMI cpu;
    cpu.setMemoryCallbacks(
        [](uint32_t) { return uint8_t{0}; },
        [=](uint32_t address) -> uint32_t {
          if (address == 0x500u) return 0x12345678u;
          if (address == 0x504u)
            throw ARM7TDMI::MemoryAccessFault(address, false, false);
          if (address == 0x508u) return 0x87654321u;
          return 0u;
        },
        [](uint32_t, uint8_t) {},
        [](uint32_t, uint32_t) {},
        [](uint32_t) { return uint16_t{0xC806u}; }); // LDMIA r0!,{r1,r2}
    cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
                ARM7TDMI::kFlagT);
    cpu.setReg(ARM7TDMI::kPc, instructionAddress);
    cpu.setReg(0, 0x500u);
    cpu.setReg(1, 0u);
    cpu.setReg(2, 0x22222222u);
    cpu.step();
    require(cpu.mode() == ARM7TDMI::Mode::kAbort &&
                cpu.reg(0) == 0x508u &&
                cpu.reg(1) == 0x12345678u &&
                cpu.reg(2) == 0x22222222u,
            "aborted Thumb LDM updates base and suppresses post-abort loads");
  }
  {
    ARM7TDMI cpu;
    cpu.setMemoryCallbacks(
        [](uint32_t) { return uint8_t{0}; },
        [=](uint32_t address) -> uint32_t {
          throw ARM7TDMI::MemoryAccessFault(address, true, false);
        },
        [](uint32_t, uint8_t) {},
        [](uint32_t, uint32_t) {});
    cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
    cpu.setReg(ARM7TDMI::kPc, instructionAddress);
    cpu.step();
    require(cpu.mode() == ARM7TDMI::Mode::kAbort &&
                cpu.reg(ARM7TDMI::kPc) == 0x0Cu &&
                cpu.reg(ARM7TDMI::kLr) == instructionAddress + 4u,
            "instruction fetch fault enters Prefetch Abort with LR=PC+4");
    const auto abort = cpu.lastAbortInfo();
    require(abort.valid && abort.address == instructionAddress &&
                abort.instructionFetch && !abort.write,
            "ARM7 Prefetch Abort retains the failed fetch address");
  }
}

void testCpuStepFetch() {
  ARM7TDMI cpu;
  std::array<uint8_t, 16> memory{};
  memory[0] = 0x2A;
  memory[1] = 0x00;
  memory[2] = 0xA0;
  memory[3] = 0xE3;  // MOV r0,#42
  cpu.setMemoryCallbacks(
      [&](uint32_t a) { return memory.at(a); },
      [&](uint32_t a) {
        return static_cast<uint32_t>(memory.at(a)) |
               (static_cast<uint32_t>(memory.at(a + 1u)) << 8u) |
               (static_cast<uint32_t>(memory.at(a + 2u)) << 16u) |
               (static_cast<uint32_t>(memory.at(a + 3u)) << 24u);
      },
      [&](uint32_t a, uint8_t v) { memory.at(a) = v; },
      [&](uint32_t a, uint32_t v) {
        for (uint32_t i = 0; i < 4; i++)
          memory.at(a + i) = static_cast<uint8_t>(v >> (8u * i));
      });
  cpu.setReg(ARM7TDMI::kPc, 0);
  cpu.step();
  require(cpu.reg(0) == 42u && cpu.reg(ARM7TDMI::kPc) == 4u,
          "step fetches and executes one ARM opcode from memory");
  memory[4] = 0x01;
  memory[5] = 0x20;  // Thumb MOV r0,#1
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagT);
  cpu.setReg(ARM7TDMI::kPc, 4);
  cpu.step();
  require(cpu.reg(0) == 1u && cpu.reg(ARM7TDMI::kPc) == 6u,
          "step fetches and executes one Thumb opcode from memory");
}

void testThumbInterruptReturnAddress() {
  ARM7TDMI cpu;
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagT);
  cpu.setReg(ARM7TDMI::kPc, 0x08001000u);
  cpu.setMemoryCallbacks([](uint32_t) { return uint8_t{0}; },
                         [](uint32_t) { return uint32_t{0}; },
                         [](uint32_t, uint8_t) {}, [](uint32_t, uint32_t) {},
                         [](uint32_t) { return uint16_t{0x46C0u}; });
  cpu.setIrqLine(true);
  cpu.step();
  require(cpu.mode() == ARM7TDMI::Mode::kIrq, "Thumb IRQ enters IRQ mode");
  require(cpu.reg(ARM7TDMI::kLr) == 0x08001004u,
          "Thumb IRQ LR is the next instruction plus four");
  cpu.setIrqLine(false);
  cpu.executeArmInstruction(0xE25EF004u); // SUBS pc,lr,#4
  require(cpu.mode() == ARM7TDMI::Mode::kSystem && cpu.thumbState() &&
              cpu.reg(ARM7TDMI::kPc) == 0x08001000u,
          "Thumb IRQ return restores T and retries the interrupted instruction");
}

void testInterruptSampling() {
  ARM7TDMI cpu;
  cpu.setReg(ARM7TDMI::kPc, 0x08001000u);
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
  cpu.setMemoryCallbacks([](uint32_t) { return uint8_t{0}; },
                         [](uint32_t) { return uint32_t{0xE1A00000u}; },
                         [](uint32_t, uint8_t) {}, [](uint32_t, uint32_t) {});
  cpu.setIrqLine(true);
  cpu.step();
  require(cpu.mode() == ARM7TDMI::Mode::kIrq && cpu.reg(ARM7TDMI::kPc) == 0x18u,
          "unmasked IRQ is sampled before the next instruction");
  require(cpu.reg(ARM7TDMI::kLr) == 0x08001008u,
          "ARM IRQ saves the instruction address plus eight");
  cpu.executeArmInstruction(0xE25EF004u); // SUBS pc,lr,#4
  require(cpu.mode() == ARM7TDMI::Mode::kSystem &&
              cpu.reg(ARM7TDMI::kPc) == 0x08001004u,
          "ARM IRQ return restores CPSR and resumes the next instruction");

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagI);
  cpu.setReg(ARM7TDMI::kPc, 0x08002000u);
  cpu.step();
  require(cpu.mode() == ARM7TDMI::Mode::kSystem &&
              cpu.reg(ARM7TDMI::kPc) == 0x08002004u,
          "CPSR I mask suppresses IRQ sampling");

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
  cpu.setFiqLine(true);
  cpu.step();
  require(cpu.mode() == ARM7TDMI::Mode::kFiq && cpu.reg(ARM7TDMI::kPc) == 0x1Cu,
          "unmasked FIQ has priority over IRQ and enters vector 0x1C");
}

void testAddWithCarry() {
  const auto carry =
      ARM7TDMI::addWithCarry(std::numeric_limits<uint32_t>::max(), 0, true);
  require(carry.value == 0 && carry.carry && !carry.overflow,
          "unsigned carry is independent from signed overflow");

  const auto overflow = ARM7TDMI::addWithCarry(0x7FFFFFFFu, 0, true);
  require(overflow.value == 0x80000000u && !overflow.carry && overflow.overflow,
          "signed overflow is detected");

  const auto ordinary = ARM7TDMI::addWithCarry(12, 30, false);
  require(ordinary.value == 42 && !ordinary.carry && !ordinary.overflow,
          "ordinary addition leaves carry and overflow clear");
}

void testMultiplyCycleAccounting() {
  ARM7TDMI cpu;
  uint32_t opcode = 0xE0000291u;  // MUL r0,r1,r2
  cpu.setMemoryCallbacks(
      [&opcode](uint32_t address) {
        return static_cast<uint8_t>((opcode >> (8u * (address & 3u))) & 0xFFu);
      },
      [&opcode](uint32_t) { return opcode; }, [](uint32_t, uint8_t) {},
      [](uint32_t, uint32_t) {});
  cpu.setReg(ARM7TDMI::kPc, 0x08000000u);
  cpu.setReg(1, 7u);
  cpu.setReg(2, 0x7Fu);
  cpu.step();
  require(cpu.lastStepCycles() == 1u,
          "8-bit ARM multiplier uses one internal cycle");
  cpu.setReg(ARM7TDMI::kPc, 0x08000004u);
  cpu.setReg(2, 0x12345678u);
  cpu.step();
  require(cpu.lastStepCycles() == 4u,
          "32-bit ARM multiplier uses four internal cycles");

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagT);
  opcode = 0x4348u;  // MUL r0,r1
  cpu.setReg(ARM7TDMI::kPc, 0x08000008u);
  cpu.setReg(1, 0x7Fu);
  cpu.step();
  require(cpu.lastStepCycles() == 1u,
          "Thumb MUL uses variable multiplier timing");
}

void testStepPipelineCycleAccounting() {
  ARM7TDMI cpu;
  cpu.setReg(ARM7TDMI::kPc, 0x08000000u);
  uint32_t opcode = 0xE3A00001u;  // MOV r0,#1
  cpu.setMemoryCallbacks(
      [&opcode](uint32_t address) {
        return static_cast<uint8_t>((opcode >> (8u * (address & 3u))) & 0xFFu);
      },
      [&opcode](uint32_t) { return opcode; }, [](uint32_t, uint8_t) {},
      [](uint32_t, uint32_t) {});
  cpu.step();
  require(cpu.reg(0) == 1u && cpu.lastStepCycles() == 1u,
          "sequential ARM instruction reports its internal cycle");
  opcode = 0xEAFFFFFEu;  // B to the same instruction address
  cpu.setReg(ARM7TDMI::kPc, 0x08000004u);
  cpu.step();
  require(cpu.reg(ARM7TDMI::kPc) == 0x08000004u && cpu.lastStepCycles() == 3u,
          "taken ARM branch includes pipeline refill cycles");

  opcode = 0xEAFFFFFFu;  // B to the next instruction (PC+8-4).
  cpu.setReg(ARM7TDMI::kPc, 0x08000008u);
  cpu.step();
  require(cpu.reg(ARM7TDMI::kPc) == 0x0800000Cu &&
              cpu.lastStepCycles() == 3u,
          "ARM branch to the sequential address still pays refill cycles");

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagT);
  opcode = 0xE7FFu;  // Thumb B to the next instruction (PC+4-2).
  cpu.setReg(ARM7TDMI::kPc, 0x08000010u);
  cpu.step();
  require(cpu.reg(ARM7TDMI::kPc) == 0x08000012u &&
              cpu.lastStepCycles() == 3u,
          "Thumb branch to the sequential address still pays refill cycles");

  // A condition-failed branch advances normally and must not flush/refill.
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
  opcode = 0x0A000000u;  // BEQ, not taken while Z is clear.
  cpu.setReg(ARM7TDMI::kPc, 0x08000014u);
  cpu.step();
  require(cpu.reg(ARM7TDMI::kPc) == 0x08000018u &&
              cpu.lastStepCycles() == 1u &&
              !cpu.lastStepFlushedPipeline(),
          "untaken ARM conditional branch does not flush or refill");

  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
              ARM7TDMI::kFlagT);
  opcode = 0xD000u;  // Thumb BEQ, not taken while Z is clear.
  cpu.setReg(ARM7TDMI::kPc, 0x08000018u);
  cpu.step();
  require(cpu.reg(ARM7TDMI::kPc) == 0x0800001Au &&
              cpu.lastStepCycles() == 1u &&
              !cpu.lastStepFlushedPipeline(),
          "untaken Thumb conditional branch does not flush or refill");
}

}  // namespace

int main() {
  testResetAndRegisterFile();
  testRegisterBounds();
  testBankedRegisters();
  testSavedProgramStatusRegisters();
  testFlagsAndConditions();
  testExceptionEntryAndReturn();
  testArmDataProcessing();
  testArmMultiply();
  testArmLoadStore();
  testThumbExecution();
  testArmSystemInstructions();
  testArmBlockTransfers();
  testCpuStepFetch();
  testStepPipelineCycleAccounting();
  testMultiplyCycleAccounting();
  testThumbStackAndHighRegisters();
  testUserBankBlockTransfers();
  testAddWithCarry();
  testInterruptSampling();
  testThumbInterruptReturnAddress();
  testOddThumbHalfwordTransferIsUndefined();
  testMemoryAbortSignals();
  std::cout << "ARM7TDMI architectural state tests passed\n";
  return EXIT_SUCCESS;
}

#include "emulators/cpu/nds_arm9/NDSARM9.hh"

#include <array>
#include <cassert>
#include <cstdint>

int main() {
  NDSARM9 cpu;
  std::array<uint32_t, 16> memory{};
  cpu.setMemoryCallbacks(
      [&memory](uint32_t address) { return memory[(address >> 2u) & 15u]; },
      [&memory](uint32_t address, uint32_t value) {
        memory[(address >> 2u) & 15u] = value;
      });

  // MOV r0, #0x12; MOV r1, #0x34; ADD r2, r0, r1.
  cpu.state().setReg(15, 0u);
  cpu.executeArmInstruction(0xE3A00012u);
  assert(cpu.state().reg(0) == 0x12u);
  assert(cpu.state().reg(15) == 4u);
  cpu.executeArmInstruction(0xE3A01034u);
  cpu.executeArmInstruction(0xE0802001u);
  assert(cpu.state().reg(2) == 0x46u);

  // ADDS r3, r0, r1 updates Z/N/C/V; result is 0x46 and not zero.
  cpu.executeArmInstruction(0xE0903001u);
  assert(cpu.state().reg(3) == 0x46u);
  assert((cpu.state().cpsr() & (1u << 30u)) == 0u);

  // CMP r0, r0 sets Z and carry (no destination register write).
  const uint32_t oldR0 = cpu.state().reg(0);
  cpu.executeArmInstruction(0xE1500000u);
  assert(cpu.state().reg(0) == oldR0);
  assert((cpu.state().cpsr() & (1u << 30u)) != 0u);
  assert((cpu.state().cpsr() & (1u << 29u)) != 0u);

  // A failed EQ condition skips the instruction and advances PC.
  cpu.state().setReg(15, 0x20u);
  cpu.executeArmInstruction(0x13A040FFu); // MOVNE r4, #255
  assert(cpu.state().reg(4) == 0u);
  assert(cpu.state().reg(15) == 0x24u);

  // Unsupported encodings take Undefined Instruction rather than silently NOP.
  cpu.state().setReg(15, 0x40u);
  cpu.executeArmInstruction(0xE1A00000u); // This is a valid MOV register alias.
  assert(cpu.state().reg(15) == 0x44u);

  // B and BL apply the signed PC+8 displacement and flush the pipeline.
  cpu.state().setReg(15, 0x80u);
  cpu.executeArmInstruction(0xEA000000u);
  assert(cpu.state().reg(15) == 0x88u);
  assert(cpu.lastStepFlushedPipeline());
  cpu.state().setReg(15, 0xA0u);
  cpu.executeArmInstruction(0xEB000000u);
  assert(cpu.state().reg(14) == 0xA4u);
  assert(cpu.state().reg(15) == 0xA8u);

  // BX selects Thumb state from target bit zero.
  cpu.state().setReg(0, 0x101u);
  cpu.state().setReg(15, 0xB0u);
  cpu.executeArmInstruction(0xE12FFF10u);
  assert((cpu.state().cpsr() & (1u << 5u)) != 0u);
  assert(cpu.state().reg(15) == 0x100u);
  assert(cpu.lastStepFlushedPipeline());
  assert(cpu.state().setCpsr(cpu.state().cpsr() & ~(1u << 5u)));

  cpu.state().setReg(15, 0x40u);
  cpu.executeArmInstruction(0xEE000010u); // Unimplemented CP15 operation.
  assert(cpu.state().mode() == NDSARM9State::Mode::Undefined);
  assert(cpu.state().reg(15) == 0x04u);
}

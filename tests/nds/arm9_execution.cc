#include "emulators/cpu/nds_arm9/NDSARM9.hh"

#include <array>
#include <cassert>
#include <cstdint>

int main() {
  NDSARM9 cpu;
  std::array<uint32_t, 16> memory{};
  const auto attachTestMemory = [&cpu, &memory]() {
    cpu.setMemoryCallbacks(
        [&memory](uint32_t address) {
          const uint32_t word = memory[(address >> 2u) & 15u];
          return static_cast<uint8_t>(word >> ((address & 3u) * 8u));
        },
        [&memory](uint32_t address) { return memory[(address >> 2u) & 15u]; },
        [&memory](uint32_t address, uint8_t value) {
          uint32_t& word = memory[(address >> 2u) & 15u];
          const unsigned shift = (address & 3u) * 8u;
          word = (word & ~(0xFFu << shift)) | (uint32_t{value} << shift);
        },
        [&memory](uint32_t address, uint32_t value) {
          memory[(address >> 2u) & 15u] = value;
        });
  };
  attachTestMemory();

  // step() fetches an ARM opcode from the attached instruction path.
  memory[0] = 0xE3A0007Fu; // MOV r0, #127
  cpu.state().setReg(15, 0u);
  cpu.step();
  assert(cpu.state().reg(0) == 127u);
  assert(cpu.state().reg(15) == 4u);

  // Thumb fetch and core immediate ALU/branch instructions.
  assert(cpu.state().setCpsr(cpu.state().cpsr() | (1u << 5u)));
  cpu.state().setReg(15,0u);
  memory[0]=0x2107202Au; // MOV r0,#42 ; MOV r1,#7
  cpu.step(); assert(cpu.state().reg(0)==42u); assert(cpu.state().reg(15)==2u);
  cpu.step(); assert(cpu.state().reg(1)==7u); assert(cpu.state().reg(15)==4u);
  cpu.executeThumbInstruction(0x3001u); assert(cpu.state().reg(0)==43u);
  // Register LSL by zero preserves the old carry flag.
  cpu.state().setReg(0,1u); cpu.state().setReg(1,0u);
  cpu.state().setCpsr(cpu.state().cpsr() | (1u<<29u));
  cpu.state().setCpsr(cpu.state().cpsr() | (1u<<30u));
  cpu.executeThumbInstruction(0x4088u);
  assert(cpu.state().reg(0)==1u);
  assert((cpu.state().cpsr()&(1u<<29u))!=0u);
  assert((cpu.state().cpsr()&(1u<<30u))==0u);
  // Register ROR by zero also preserves C while refreshing N/Z.
  cpu.state().setCpsr(cpu.state().cpsr() | (1u<<29u) | (1u<<30u));
  cpu.executeThumbInstruction(0x41C8u);
  assert((cpu.state().cpsr()&(1u<<29u))!=0u);
  assert((cpu.state().cpsr()&(1u<<30u))==0u);

  // Thumb register-offset load/store encodings follow STR, STRH, STRB,
  // LDSB, LDR, LDRH, LDRB and LDSH in opcode order.
  const auto thumbTransfer=[](unsigned op,unsigned rd,unsigned rb,unsigned ro){
    return static_cast<uint16_t>(0x5000u|(op<<9u)|(ro<<6u)|(rb<<3u)|rd);
  };
  cpu.state().setReg(0,0x20u);
  cpu.state().setReg(1,0u);
  cpu.state().setReg(2,0x11223344u);
  cpu.executeThumbInstruction(thumbTransfer(0u,2u,0u,1u)); // STR r2,[r0,r1]
  assert(memory[8]==0x11223344u);
  cpu.state().setReg(1,1u);
  cpu.executeThumbInstruction(thumbTransfer(4u,3u,0u,1u)); // LDR r3,[r0,r1]
  assert(cpu.state().reg(3)==0x44112233u); // unaligned word rotate
  // Keep the halfword case isolated from the preceding unaligned LDR.
  cpu.state().setReg(0,0x24u);
  cpu.state().setReg(1,0u);
  cpu.state().setReg(2,0x0000FF80u);
  memory[9]=0u;
  cpu.executeThumbInstruction(thumbTransfer(1u,2u,0u,1u)); // STRH
  assert(memory[9]==0x0000FF80u);
  cpu.executeThumbInstruction(thumbTransfer(5u,3u,0u,1u)); // LDRH
  assert(cpu.state().reg(3)==0xFF80u);
  cpu.state().setReg(1,1u);
  cpu.state().setReg(2,0x80u);
  cpu.executeThumbInstruction(thumbTransfer(2u,2u,0u,1u)); // STRB
  assert((memory[9]&0xFF00u)==0x8000u);
  cpu.executeThumbInstruction(thumbTransfer(3u,3u,0u,1u)); // LDSB
  assert(cpu.state().reg(3)==0xFFFFFF80u);
  cpu.executeThumbInstruction(thumbTransfer(6u,3u,0u,1u)); // LDRB
  assert(cpu.state().reg(3)==0x80u);
  memory[9]=0xFF808000u; // signed halfword at +2 and signed byte at +1
  cpu.state().setReg(1,2u);
  cpu.executeThumbInstruction(thumbTransfer(7u,3u,0u,1u)); // LDSH, even
  assert(cpu.state().reg(3)==0xFFFFFF80u);
  cpu.state().setReg(1,1u);
  cpu.executeThumbInstruction(thumbTransfer(7u,3u,0u,1u)); // LDSH, odd -> LDSB
  assert(cpu.state().reg(3)==0xFFFFFF80u);

  // Thumb LDMIA suppresses base writeback when the base is in the list.
  memory[8]=0x00000030u;
  memory[9]=0x00000040u;
  cpu.state().setReg(0,0x20u);
  cpu.executeThumbInstruction(0xC803u); // LDMIA r0!, {r0, r1}
  assert(cpu.state().reg(0)==0x30u);
  assert(cpu.state().reg(1)==0x40u);
  cpu.state().setReg(0,43u);
  cpu.executeThumbInstruction(0x2800u); assert((cpu.state().cpsr()&(1u<<30u))==0u);
  cpu.state().setReg(15,12u); // B +0 branches from PC+4 to 0x10.
  cpu.executeThumbInstruction(0xE000u); assert(cpu.state().reg(15)==16u);
  assert(cpu.lastStepFlushedPipeline());

  // Conditional Thumb branches use the CPSR condition flags and PC+4.
  cpu.state().setReg(15,0x400u);
  cpu.state().setCpsr(cpu.state().cpsr() | (1u<<30u));
  cpu.executeThumbInstruction(0xD000u); // BEQ +0
  assert(cpu.state().reg(15)==0x404u);
  assert(cpu.lastStepFlushedPipeline());
  cpu.state().setReg(15,0x500u);
  cpu.state().setCpsr(cpu.state().cpsr() & ~(1u<<30u));
  cpu.executeThumbInstruction(0xD100u); // BNE +0
  assert(cpu.state().reg(15)==0x504u);
  assert(cpu.lastStepFlushedPipeline());

  // Thumb BL uses a signed high-offset prefix and a low-offset suffix.
  cpu.state().setReg(15,0x100u);
  cpu.executeThumbInstruction(0xF000u); // high offset = 0
  assert(cpu.state().reg(14)==0x104u);
  assert(cpu.state().reg(15)==0x102u);
  cpu.executeThumbInstruction(0xF802u); // target = 0x108, LR = return|1
  assert(cpu.state().reg(15)==0x108u);
  assert(cpu.state().reg(14)==0x105u);
  assert(cpu.lastStepFlushedPipeline());

  // A negative BL high part sign-extends before applying the low part.
  cpu.state().setReg(15,0x200u);
  cpu.executeThumbInstruction(0xF7FFu);
  assert(cpu.state().reg(14)==0xFFFFF204u);
  cpu.executeThumbInstruction(0xF800u);
  assert(cpu.state().reg(15)==0xFFFFF204u);
  assert(cpu.state().reg(14)==0x205u);

  // Thumb BLX suffix switches to ARM state and aligns the destination.
  assert(cpu.state().setCpsr(cpu.state().cpsr() | (1u<<5u)));
  cpu.state().setReg(15,0x300u);
  cpu.executeThumbInstruction(0xF000u);
  cpu.executeThumbInstruction(0xE800u);
  assert((cpu.state().cpsr()&(1u<<5u))==0u);
  assert(cpu.state().reg(15)==0x304u);
  assert(cpu.state().reg(14)==0x305u);
  assert(cpu.lastStepFlushedPipeline());

  assert(cpu.state().setCpsr(cpu.state().cpsr() & ~(1u<<5u)));

  // ARMv5TE CLZ counts leading zero bits without changing condition flags.
  cpu.state().setReg(0,0u);
  cpu.executeArmInstruction(0xE16F1F10u); // CLZ r1, r0
  assert(cpu.state().reg(1)==32u);
  cpu.state().setReg(0,1u);
  cpu.executeArmInstruction(0xE16F1F10u);
  assert(cpu.state().reg(1)==31u);
  cpu.state().setReg(0,0x80000000u);
  cpu.executeArmInstruction(0xE16F1F10u);
  assert(cpu.state().reg(1)==0u);
  cpu.state().setReg(0,0x00010000u);
  cpu.executeArmInstruction(0xE16F1F10u);
  assert(cpu.state().reg(1)==15u);

  // ARMv5TE QADD/QSUB/QDADD/QDSUB saturate signed 32-bit results and
  // set the sticky CPSR.Q flag without modifying NZCV.
  const auto saturating = [](unsigned operation, unsigned rd,
                             unsigned rn, unsigned rm) {
    return 0xE1000050u | (operation << 21u) | (rn << 16u) |
           (rd << 12u) | rm;
  };
  cpu.state().setReg(0, 1u);
  cpu.state().setReg(1, 2u);
  const uint32_t nzcvBeforeQ = cpu.state().cpsr() & 0xF0000000u;
  cpu.executeArmInstruction(saturating(0u, 2u, 0u, 1u)); // QADD
  assert(cpu.state().reg(2) == 3u);
  assert((cpu.state().cpsr() & (1u << 27u)) == 0u);
  assert((cpu.state().cpsr() & 0xF0000000u) == nzcvBeforeQ);

  cpu.state().setReg(0, 0x7FFFFFFFu);
  cpu.state().setReg(1, 1u);
  cpu.executeArmInstruction(saturating(0u, 2u, 0u, 1u));
  assert(cpu.state().reg(2) == 0x7FFFFFFFu);
  assert((cpu.state().cpsr() & (1u << 27u)) != 0u);

  // QSUB saturates at INT32_MIN; Q remains set until explicitly cleared.
  cpu.state().setReg(0, 0x80000000u);
  cpu.state().setReg(1, 1u);
  cpu.executeArmInstruction(saturating(2u, 2u, 0u, 1u));
  assert(cpu.state().reg(2) == 0x80000000u);
  assert((cpu.state().cpsr() & (1u << 27u)) != 0u);

  // QDADD saturates the doubled operand before performing the addition.
  cpu.state().setCpsr(cpu.state().cpsr() & ~(1u << 27u));
  cpu.state().setReg(0, 0u);
  cpu.state().setReg(1, 0x40000000u);
  cpu.executeArmInstruction(saturating(1u, 2u, 0u, 1u));
  assert(cpu.state().reg(2) == 0x7FFFFFFFu);
  assert((cpu.state().cpsr() & (1u << 27u)) != 0u);

  // Non-saturating double operations distinguish QDADD from QSUB
  // and QDSUB from the ordinary subtraction operation.
  cpu.state().setCpsr(cpu.state().cpsr() & ~(1u << 27u));
  cpu.state().setReg(0, 10u);
  cpu.state().setReg(1, 2u);
  cpu.executeArmInstruction(saturating(1u, 2u, 0u, 1u)); // QDADD
  assert(cpu.state().reg(2) == 14u);
  cpu.executeArmInstruction(saturating(3u, 2u, 0u, 1u)); // QDSUB
  assert(cpu.state().reg(2) == 6u);

  // QDSUB also reports saturation in its doubling stage.
  cpu.state().setCpsr(cpu.state().cpsr() & ~(1u << 27u));
  cpu.state().setReg(0, 0u);
  cpu.state().setReg(1, 0x80000000u);
  cpu.executeArmInstruction(saturating(3u, 2u, 0u, 1u));
  assert(cpu.state().reg(2) == 0x7FFFFFFFu);
  assert((cpu.state().cpsr() & (1u << 27u)) != 0u);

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

  // A failed NE condition skips the instruction and advances PC.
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

  // Word and byte single transfers, including unaligned word rotation.
  cpu.state().setReg(1, 0x100u);
  cpu.state().setReg(0, 0x12345678u);
  cpu.executeArmInstruction(0xE5810004u); // STR r0, [r1, #4]
  assert(memory[1] == 0x12345678u);
  cpu.executeArmInstruction(0xE5912004u); // LDR r2, [r1, #4]
  assert(cpu.state().reg(2) == 0x12345678u);
  cpu.executeArmInstruction(0xE5912005u); // Unaligned LDR rotates the word at 0x104 by 8.
  assert(cpu.state().reg(2) == 0x78123456u);
  cpu.executeArmInstruction(0xE5D13005u); // LDRB r3, [r1, #5]
  assert(cpu.state().reg(3) == 0x56u);
  cpu.state().setReg(4, 0xAAu);
  cpu.executeArmInstruction(0xE5C14006u); // STRB r4, [r1, #6]
  assert(static_cast<uint8_t>(memory[1] >> 16u) == 0xAAu);

  // SWP exchanges a complete aligned word and returns the previous value.
  memory[1] = 0x11223344u;
  cpu.state().setReg(0, 0xAABBCCDDu);
  cpu.state().setReg(1, 0x104u);
  cpu.executeArmInstruction(0xE1012090u); // SWP r2, r0, [r1]
  assert(cpu.state().reg(2) == 0x11223344u);
  assert(memory[1] == 0xAABBCCDDu);

  // SWPB exchanges only the addressed byte and preserves adjacent lanes.
  cpu.state().setReg(0, 0xEEu);
  cpu.state().setReg(1, 0x105u);
  cpu.executeArmInstruction(0xE1412090u); // SWPB r2, r0, [r1]
  assert(cpu.state().reg(2) == 0xCCu);
  assert(memory[1] == 0xAABBEEDD);
  memory[1] = 0x12345678u; // Restore the word used by the following post-index test.
  cpu.state().setReg(1, 0x104u);
  cpu.executeArmInstruction(0xE4912004u); // LDR r2, [r1], #4
  assert(cpu.state().reg(2) == 0x12345678u);
  assert(cpu.state().reg(1) == 0x108u);

  // MRS reads CPSR and the current exception mode's SPSR.
  cpu.state().setReg(15, 0x60u);
  cpu.executeArmInstruction(0xE10F0000u); // MRS r0, CPSR
  assert(cpu.state().reg(0) == cpu.state().cpsr());
  cpu.state().setReg(15, 0x60u);
  cpu.executeArmInstruction(0xE14F1000u); // MRS r1, SPSR (reset Supervisor mode)
  assert(cpu.state().reg(1) == cpu.state().spsr());

  // MSR CPSR_f updates only the selected flag byte.
  const uint32_t beforeFlagsWrite =
      cpu.state().cpsr() & ~0xFF000000u;
  cpu.state().setReg(2, NDSARM9State::kFlagN | NDSARM9State::kFlagC);
  cpu.executeArmInstruction(0xE128F002u); // MSR CPSR_f, r2
  assert((cpu.state().cpsr() & 0xFF000000u) ==
         (NDSARM9State::kFlagN | NDSARM9State::kFlagC));
  assert((cpu.state().cpsr() & ~0xFF000000u) == beforeFlagsWrite);

  // MSR CPSR_c can switch processor mode and banked registers.
  cpu.state().setReg(3, static_cast<uint32_t>(NDSARM9State::Mode::Irq));
  cpu.executeArmInstruction(0xE121F003u); // MSR CPSR_c, r3
  assert(cpu.state().mode() == NDSARM9State::Mode::Irq);
  cpu.state().setReg(3, static_cast<uint32_t>(NDSARM9State::Mode::Supervisor));
  cpu.executeArmInstruction(0xE121F003u);
  assert(cpu.state().mode() == NDSARM9State::Mode::Supervisor);

  // MSR SPSR_f changes only the saved condition flags.
  cpu.state().setSpsr(0xA0000013u);
  cpu.state().setReg(2, NDSARM9State::kFlagZ);
  cpu.executeArmInstruction(0xE168F002u); // MSR SPSR_f, r2
  assert((cpu.state().spsr() & 0xFF000000u) == NDSARM9State::kFlagZ);
  assert((cpu.state().spsr() & 0x00FFFFFFu) == 0x13u);

  // User mode cannot change CPSR control bits, but can change flags.
  const uint32_t userMode =
      (cpu.state().cpsr() & ~NDSARM9State::kModeMask) |
      static_cast<uint32_t>(NDSARM9State::Mode::User);
  assert(cpu.state().setCpsr(userMode));
  cpu.state().setReg(3, static_cast<uint32_t>(NDSARM9State::Mode::Supervisor));
  cpu.executeArmInstruction(0xE121F003u); // ignored privileged control field
  assert(cpu.state().mode() == NDSARM9State::Mode::User);
  cpu.state().setReg(2, NDSARM9State::kFlagV);
  cpu.executeArmInstruction(0xE128F002u); // user MSR CPSR_f, r2
  assert((cpu.state().cpsr() & 0xFF000000u) == NDSARM9State::kFlagV);
  cpu.state().setReg(15, 0x70u);
  cpu.executeArmInstruction(0xE14F1000u); // MRS SPSR is undefined in User mode
  assert(cpu.state().mode() == NDSARM9State::Mode::Undefined);

  // MUL/MLA 32-bit multiplication and accumulation.
  cpu.state().setReg(0, 7u);
  cpu.state().setReg(1, 9u);
  cpu.executeArmInstruction(0xE0010190u); // MUL r1, r0, r1 (Rd=1, Rm=0, Rs=1)
  assert(cpu.state().reg(1) == 63u);
  cpu.state().setReg(0, 7u);
  cpu.state().setReg(1, 9u);
  cpu.state().setReg(2, 5u);
  cpu.executeArmInstruction(0xE0222190u); // MLA r2, r0, r1, r2
  assert(cpu.state().reg(2) == 68u);

  // UMULL/SMULL and their accumulating variants write a 64-bit result.
  cpu.state().setReg(0, 0xFFFFFFFFu);
  cpu.state().setReg(1, 2u);
  cpu.executeArmInstruction(0xE0810190u); // UMULL r0, r1, r0, r1
  assert(cpu.state().reg(0) == 0xFFFFFFFEu);
  assert(cpu.state().reg(1) == 1u);
  cpu.state().setReg(0, 0xFFFFFFFFu);
  cpu.state().setReg(1, 2u);
  cpu.executeArmInstruction(0xE0C10190u); // SMULL r0, r1, r0, r1
  assert(cpu.state().reg(0) == 0xFFFFFFFEu);
  assert(cpu.state().reg(1) == 0xFFFFFFFFu);
  cpu.state().setReg(0, 3u);
  cpu.state().setReg(1, 4u);
  cpu.state().setReg(2, 1u);
  cpu.state().setReg(3, 0u);
  cpu.executeArmInstruction(0xE0A32190u); // UMLAL r2, r3, r0, r1
  assert(cpu.state().reg(2) == 13u);
  assert(cpu.state().reg(3) == 0u);

  // LDM/STM increment-after and decrement-before transfer registers in
  // ascending register order and apply writeback after the transfer.
  cpu.state().setReg(1, 0x100u);
  cpu.state().setReg(0, 0x11223344u);
  cpu.state().setReg(2, 0x55667788u);
  cpu.executeArmInstruction(0xE8A10005u); // STMIA r1!, {r0, r2}
  assert(memory[0] == 0x11223344u);
  assert(memory[1] == 0x55667788u);
  assert(cpu.state().reg(1) == 0x108u);
  cpu.state().setReg(1, 0x100u); // Reload from the original transfer base.
  cpu.state().setReg(0, 0u);
  cpu.state().setReg(2, 0u);
  cpu.executeArmInstruction(0xE8B10005u); // LDMIA r1!, {r0, r2}
  assert(cpu.state().reg(0) == 0x11223344u);
  assert(cpu.state().reg(2) == 0x55667788u);
  assert(cpu.state().reg(1) == 0x108u);

  // STMDB/LDMDB implement the full-descending stack convention.
  cpu.state().setReg(1, 0x120u);
  cpu.state().setReg(3, 0xAABBCCDDu);
  cpu.executeArmInstruction(0xE9210008u); // STMDB r1!, {r3}
  assert(memory[7] == 0xAABBCCDDu);
  assert(cpu.state().reg(1) == 0x11Cu);
  cpu.state().setReg(3, 0u);
  cpu.state().setReg(1, 0x120u);
  cpu.executeArmInstruction(0xE9310008u); // LDMDB r1!, {r3}
  assert(cpu.state().reg(3) == 0xAABBCCDDu);
  assert(cpu.state().reg(1) == 0x11Cu);

  // Halfword and signed transfers use the ARM extra-load/store encoding.
  const auto extraTransfer = [](bool load, unsigned operation,
                                unsigned rd, unsigned rn, unsigned offset) {
    return 0xE0000090u | (1u << 24u) | (1u << 23u) |
           (1u << 22u) | (uint32_t{load} << 20u) |
           (rn << 16u) | (rd << 12u) |
           ((offset & 0xF0u) << 4u) | (operation << 5u) |
           (1u << 4u) | (offset & 0xFu);
  };
  cpu.state().setReg(1, 0x100u);
  cpu.state().setReg(0, 0xBEEFu);
  memory[1] = 0u; // Isolate STRH from the earlier word-transfer fixtures.
  cpu.executeArmInstruction(extraTransfer(false, 1u, 0u, 1u, 4u)); // STRH
  assert(memory[1] == 0x0000BEEFu);
  cpu.executeArmInstruction(extraTransfer(true, 1u, 2u, 1u, 4u)); // LDRH
  assert(cpu.state().reg(2) == 0xBEEFu);

  // LDRSB and LDRSH sign-extend their source values to 32 bits.
  memory[1] = (memory[1] & 0xFFFF0000u) | 0x000080FFu;
  cpu.executeArmInstruction(extraTransfer(true, 2u, 3u, 1u, 4u));
  assert(cpu.state().reg(3) == 0xFFFFFFFFu);
  cpu.executeArmInstruction(extraTransfer(true, 3u, 4u, 1u, 4u));
  assert(cpu.state().reg(4) == 0xFFFF80FFu);

  // Odd-address LDRSH follows the ARM9 signed-byte behaviour.
  cpu.executeArmInstruction(extraTransfer(true, 3u, 5u, 1u, 5u));
  assert(cpu.state().reg(5) == 0xFFFFFF80u);

  // CP15 transfers are dispatched to the ARM946E-S system-control model.
  NDSCP15 cp15;
  cpu.attachCP15(cp15);
  cpu.state().setReg(15, 0x40u);
  cpu.executeArmInstruction(0xEE100F10u); // MRC p15, 0, r0, c0, c0, 0.
  assert(cpu.state().reg(0) == 0x41059461u);
  assert(cpu.state().reg(15) == 0x44u);

  // MRC to r15 transfers only NZCV and preserves interrupt masks and mode.
  const uint32_t preserved = cpu.state().cpsr() &
      (NDSARM9State::kFlagI | NDSARM9State::kFlagF |
       NDSARM9State::kModeMask);
  cpu.executeArmInstruction(0xEE10FF10u);
  assert((cpu.state().cpsr() &
          (NDSARM9State::kFlagI | NDSARM9State::kFlagF |
           NDSARM9State::kModeMask)) == preserved);
  assert((cpu.state().cpsr() & NDSARM9State::kFlagZ) != 0u);

  // MCR p15, 0, r1, c1, c0, 0 enables both modeled TCM regions.
  cpu.state().setReg(1, NDSCP15::kControlITCMEnable |
                        NDSCP15::kControlDTCMEnable);
  cpu.executeArmInstruction(0xEE011F10u);
  assert(cp15.itcmEnabled());
  assert(cp15.dtcmEnabled());

  // Attach the real DS ARM9 memory path: fetch from main RAM and use it for
  // subsequent data transfers instead of the standalone test callbacks.
  NDSBus bus;
  NDSARM9Memory arm9Memory(bus, cp15);
  cpu.attachMemory(arm9Memory);
  arm9Memory.write32(0u, 0xE3A00066u); // MOV r0, #102 in ITCM
  cpu.state().setReg(15, 0u);
  cpu.step();
  assert(cpu.state().reg(0) == 102u);

  arm9Memory.write32(NDSBus::kMainRamBase, 0xE3A00055u); // MOV r0, #85
  cpu.state().setReg(15, NDSBus::kMainRamBase);
  cpu.step();
  assert(cpu.state().reg(0) == 85u);
  assert(cpu.state().reg(15) == NDSBus::kMainRamBase + 4u);
  cpu.state().setReg(1, NDSBus::kMainRamBase + 0x100u);
  cpu.state().setReg(0, 0xAABBCCDDu);
  cpu.executeArmInstruction(0xE5810000u); // STR r0, [r1]
  cpu.state().setReg(2, 0u);
  cpu.executeArmInstruction(0xE5912000u); // LDR r2, [r1]
  assert(cpu.state().reg(2) == 0xAABBCCDDu);

  // A non-CP15 coprocessor instruction remains an Undefined Instruction.
  cpu.state().setReg(15, 0x80u);
  cpu.executeArmInstruction(0xEE000010u);
  assert(cpu.state().mode() == NDSARM9State::Mode::Undefined);
  assert(cpu.state().reg(15) == 0x04u);

  // MOVS pc, r0 requires an SPSR; User mode takes Undefined instead of
  // attempting to restore a nonexistent saved status register.
  const uint32_t userCpsr =
      (cpu.state().cpsr() & ~NDSARM9State::kModeMask) |
      static_cast<uint32_t>(NDSARM9State::Mode::User);
  assert(cpu.state().setCpsr(userCpsr));
  cpu.state().setReg(15, 0xC0u);
  cpu.executeArmInstruction(0xE1B0F000u);
  assert(cpu.state().mode() == NDSARM9State::Mode::Undefined);
  assert(cpu.state().reg(15) == 0x04u);

  // ARM946E-S also forbids forcing CPSR.T through MSR; use BX or an
  // exception return to change state instead.
  cpu.reset();
  cpu.state().setReg(15, 0xD0u);
  cpu.state().setReg(0, NDSARM9State::kThumb);
  cpu.executeArmInstruction(0xE121F000u); // MSR CPSR_c, r0
  assert(cpu.state().mode() == NDSARM9State::Mode::Undefined);
  assert((cpu.state().cpsr() & NDSARM9State::kThumb) == 0u);
  assert(cpu.state().reg(15) == 0x04u);

  // IRQ and FIQ lines are sampled before instruction fetch and enter the
  // corresponding banked exception vectors with ARM9 return addresses.
  const uint32_t supervisorCpsr =
      (cpu.state().cpsr() &
       ~(NDSARM9State::kFlagI | NDSARM9State::kFlagF |
         NDSARM9State::kModeMask)) |
      static_cast<uint32_t>(NDSARM9State::Mode::Supervisor);
  assert(cpu.state().setCpsr(supervisorCpsr));
  cpu.state().setReg(15, 0x100u);
  cpu.setIrqLine(true);
  assert(cpu.step() == 3u);
  assert(cpu.state().mode() == NDSARM9State::Mode::Irq);
  assert(cpu.state().reg(15) == 0x18u);
  assert(cpu.state().reg(14) == 0x104u);

  const uint32_t unmaskedFiq =
      cpu.state().cpsr() & ~NDSARM9State::kFlagF;
  assert(cpu.state().setCpsr(unmaskedFiq));
  cpu.setFiqLine(true);
  assert(cpu.step() == 3u);
  assert(cpu.state().mode() == NDSARM9State::Mode::Fiq);
  assert(cpu.state().reg(15) == 0x1Cu);
  assert(cpu.state().reg(14) == 0x1Cu);

  // ARM9E-S IRQ entry from Thumb uses LR=instruction+4, clears T in the
  // handler, and SUBS pc,lr,#4 restores the original Thumb state and address.
  cpu.setFiqLine(false);
  cpu.setIrqLine(false);
  const uint32_t thumbSupervisor =
      (cpu.state().cpsr() & ~(NDSARM9State::kModeMask |
                              NDSARM9State::kFlagI |
                              NDSARM9State::kFlagF)) |
      static_cast<uint32_t>(NDSARM9State::Mode::Supervisor) |
      NDSARM9State::kThumb;
  assert(cpu.state().setCpsr(thumbSupervisor));
  cpu.state().setReg(15, 0x300u);
  cpu.setIrqLine(true);
  assert(cpu.step() == 3u);
  assert(cpu.state().mode() == NDSARM9State::Mode::Irq);
  assert(cpu.state().reg(14) == 0x304u);
  assert((cpu.state().cpsr() & NDSARM9State::kThumb) == 0u);
  assert((cpu.state().spsr() & NDSARM9State::kThumb) != 0u);
  cpu.setIrqLine(false);
  cpu.executeArmInstruction(0xE25EF004u); // SUBS pc,lr,#4
  assert(cpu.state().mode() == NDSARM9State::Mode::Supervisor);
  assert((cpu.state().cpsr() & NDSARM9State::kThumb) != 0u);
  assert(cpu.state().reg(15) == 0x300u);

  // The core can consume the ARM9-local interrupt controller's IRQ line.
  NDSInterruptController interrupts;
  cpu.reset();
  cpu.attachInterruptController(interrupts);
  assert(cpu.state().setCpsr(cpu.state().cpsr() &
                             ~NDSARM9State::kFlagI));
  cpu.state().setReg(15, 0x200u);
  interrupts.setIme(NDSInterruptController::Cpu::Arm9, 1u);
  interrupts.setIe(NDSInterruptController::Cpu::Arm9, 1u << 12u);
  interrupts.request(NDSInterruptController::Cpu::Arm9, 1u << 12u);
  assert(cpu.step() == 3u);
  assert(cpu.state().mode() == NDSARM9State::Mode::Irq);
  assert(cpu.state().reg(15) == 0x18u);

  // The ARM9 can fetch and execute its boot vector from the supplied BIOS.
  NDSBus biosBus;
  NDSCP15 biosCp15;
  NDSARM9Memory biosMemory(biosBus, biosCp15);
  NDSARM9 biosCpu;
  std::array<uint8_t, 32u * 1024u> arm9Bios{};
  constexpr uint32_t biosOpcode = 0xE3A0002Au; // MOV r0, #42
  for (unsigned byte = 0; byte < 4u; ++byte)
    arm9Bios[byte] = static_cast<uint8_t>(biosOpcode >> (byte * 8u));
  assert(biosBus.loadBios(NDSBus::Cpu::Arm9, arm9Bios.data(),
                          arm9Bios.size()));
  biosCpu.attachMemory(biosMemory);
  biosCpu.state().setReg(15, 0xFFFF0000u);
  assert(biosCpu.step() == 1u);
  assert(biosCpu.state().reg(0) == 42u);
  assert(biosCpu.state().reg(15) == 0xFFFF0004u);

  // LDM/STM with S=1 use the User register bank without switching modes.
  cpu.reset();
  attachTestMemory();  // Detach the DS bus used by the sections above.
  cpu.state().setUserReg(13, 0x13572468u);
  cpu.state().setUserReg(14, 0x24681357u);
  cpu.state().setReg(0, 0x100u);
  cpu.executeArmInstruction(0xE8E06100u); // STMIA r0!, {r8, r13, r14}^
  assert(memory[0] == cpu.state().userReg(8));
  assert(memory[1] == 0x13572468u);
  assert(memory[2] == 0x24681357u);
  assert(cpu.state().reg(0) == 0x10Cu);

  cpu.state().setUserReg(13, 0u);
  cpu.state().setUserReg(14, 0u);
  cpu.state().setReg(0, 0x100u);
  cpu.executeArmInstruction(0xE8F06100u); // LDMIA r0!, {r8, r13, r14}^
  assert(cpu.state().userReg(13) == 0x13572468u);
  assert(cpu.state().userReg(14) == 0x24681357u);
  assert(cpu.state().reg(0) == 0x10Cu);

  // LDM^ including PC restores CPSR from SPSR and returns to Thumb state.
  assert(cpu.state().setCpsr(
      (cpu.state().cpsr() & ~NDSARM9State::kModeMask) |
      static_cast<uint32_t>(NDSARM9State::Mode::Irq)));
  assert(cpu.state().setSpsr(
      static_cast<uint32_t>(NDSARM9State::Mode::User) |
      NDSARM9State::kThumb));
  memory[0] = 0xCAFEBABEu; // loaded r8
  memory[1] = 0x00001235u; // loaded PC; bit zero is ignored after SPSR restore
  cpu.state().setReg(0, 0x100u);
  cpu.executeArmInstruction(0xE8F08100u); // LDMIA r0!, {r8, pc}^
  assert(cpu.state().mode() == NDSARM9State::Mode::User);
  assert((cpu.state().cpsr() & NDSARM9State::kThumb) != 0u);
  assert(cpu.state().reg(8) == 0xCAFEBABEu);
  assert(cpu.state().reg(15) == 0x1234u);
  assert(cpu.lastStepFlushedPipeline());

  // ARMv5TE PLD is an unconditional hint and must not trap. Both
  // immediate and register-offset encodings leave architectural registers
  // untouched apart from advancing the PC.
  cpu.reset();
  cpu.state().setReg(0, 0x200u);
  cpu.state().setReg(1, 0x24u);
  cpu.state().setReg(15, 0x100u);
  const uint32_t pldRegisterBefore = cpu.state().reg(1);
  cpu.executeArmInstruction(0xF5D0F000u); // PLD [r0]
  assert(cpu.state().reg(15) == 0x104u);
  assert(cpu.state().reg(0) == 0x200u);
  assert(cpu.state().reg(1) == pldRegisterBefore);
  assert(cpu.undefinedCount() == 0u);
  cpu.state().setReg(15, 0x200u);
  cpu.executeArmInstruction(0xF7D0F001u); // PLD [r0, r1, LSL #0]
  assert(cpu.state().reg(15) == 0x204u);
  assert(cpu.undefinedCount() == 0u);

  // ARMv5TE LDRD/STRD transfer an aligned pair of consecutive words.
  cpu.reset();
  memory[0] = 0x11223344u;
  memory[1] = 0x55667788u;
  cpu.state().setReg(2, 0x100u);
  cpu.executeArmInstruction(0xE1C200D0u); // LDRD r0, r1, [r2]
  assert(cpu.state().reg(0) == 0x11223344u);
  assert(cpu.state().reg(1) == 0x55667788u);
  cpu.state().setReg(2, 0x108u);
  cpu.executeArmInstruction(0xE1C200F0u); // STRD r0, r1, [r2]
  assert(memory[2] == 0x11223344u);
  assert(memory[3] == 0x55667788u);

  // ARMv5T BLX register and immediate exchange to Thumb and set LR.
  cpu.reset();
  cpu.state().setReg(0, 0x501u);
  cpu.state().setReg(15, 0x100u);
  cpu.executeArmInstruction(0xE12FFF30u); // BLX r0
  assert((cpu.state().cpsr() & NDSARM9State::kThumb) != 0u);
  assert(cpu.state().reg(14) == 0x104u);
  assert(cpu.state().reg(15) == 0x500u);

  cpu.reset();
  cpu.state().setReg(15, 0x200u);
  cpu.executeArmInstruction(0xFA000000u); // BLX +0
  assert((cpu.state().cpsr() & NDSARM9State::kThumb) != 0u);
  assert(cpu.state().reg(14) == 0x204u);
  assert(cpu.state().reg(15) == 0x208u);

  // ARMv5T load-to-PC interworking applies to LDR, LDM and Thumb POP.
  cpu.reset();
  memory[0] = 0x00000201u;
  cpu.state().setReg(1, 0x100u);
  cpu.executeArmInstruction(0xE591F000u); // LDR pc, [r1]
  assert(((cpu.state().cpsr() & NDSARM9State::kThumb) != 0u));
  assert(cpu.state().reg(15) == 0x200u);

  cpu.reset();
  memory[0] = 0x00000301u;
  cpu.state().setReg(0, 0x100u);
  cpu.executeArmInstruction(0xE8B08000u); // LDMIA r0!, {pc}
  assert((cpu.state().cpsr() & NDSARM9State::kThumb) != 0u);
  assert(cpu.state().reg(15) == 0x300u);
  assert(cpu.state().reg(0) == 0x104u);

  cpu.reset();
  assert(cpu.state().setCpsr(cpu.state().cpsr() | NDSARM9State::kThumb));
  memory[0] = 0x00000401u;
  cpu.state().setReg(13, 0x100u);
  cpu.executeThumbInstruction(0xBD00u); // POP {pc}
  assert(((cpu.state().cpsr() & NDSARM9State::kThumb) != 0u));
  assert(cpu.state().reg(15) == 0x400u);
  assert(cpu.state().reg(13) == 0x104u);

  // ARM946E-S MPU: region 0 covers main RAM. Instruction and data
  // permissions are independent, and a denied user data read enters DAbort.
  NDSBus mpuBus;
  NDSCP15 mpu;
  NDSARM9Memory mpuMemory(mpuBus, mpu);
  NDSARM9 mpuCpu;
  mpuCpu.attachMemory(mpuMemory);
  constexpr uint32_t mpuProgram = NDSBus::kMainRamBase;
  mpuBus.write32(NDSBus::Cpu::Arm9, mpuProgram, 0xE5910000u); // LDR r0,[r1]
  mpu.writeRegister(0, 6, 0, 0, mpuProgram | 0x17u); // 4 KiB, enabled
  mpu.writeRegister(0, 5, 0, 0, 0x1u); // data: privileged RW, user denied
  mpu.writeRegister(0, 5, 0, 1, 0x3u); // instruction: user RW
  mpu.writeRegister(0, 1, 0, 0, 0x1u); // enable MPU
  mpuCpu.state().setReg(1, mpuProgram + 0x100u);
  mpuCpu.state().setReg(15, mpuProgram);
  assert(mpuCpu.state().setCpsr(
      (mpuCpu.state().cpsr() & ~NDSARM9State::kModeMask) |
      static_cast<uint32_t>(NDSARM9State::Mode::User)));
  assert(mpuCpu.step() == 3u);
  assert(mpuCpu.state().mode() == NDSARM9State::Mode::Abort);
  assert(mpuCpu.state().reg(14) == mpuProgram + 8u);
  assert(mpuCpu.state().reg(15) == 0x10u);

  // A denied instruction fetch takes Prefetch Abort with PC+4 in LR.
  mpu.reset();
  mpu.writeRegister(0, 6, 0, 0, mpuProgram | 0x17u);
  mpu.writeRegister(0, 5, 0, 0, 0x3u); // data: user RW
  mpu.writeRegister(0, 5, 0, 1, 0x1u); // instruction: user denied
  mpu.writeRegister(0, 1, 0, 0, 0x1u);
  mpuCpu.reset();
  mpuCpu.attachMemory(mpuMemory);
  mpuCpu.state().setReg(15, mpuProgram);
  assert(mpuCpu.state().setCpsr(
      (mpuCpu.state().cpsr() & ~NDSARM9State::kModeMask) |
      static_cast<uint32_t>(NDSARM9State::Mode::User)));
  assert(mpuCpu.step() == 3u);
  assert(mpuCpu.state().mode() == NDSARM9State::Mode::Abort);
  assert(mpuCpu.state().reg(14) == mpuProgram + 4u);
  assert(mpuCpu.state().reg(15) == 0x0Cu);

  // LDRT performs a User-permission data access even while the core
  // executes in Supervisor mode; region 0 therefore causes Data Abort.
  mpu.reset();
  mpuBus.write32(NDSBus::Cpu::Arm9, mpuProgram, 0xE4B10000u); // LDRT r0,[r1]
  mpu.writeRegister(0, 6, 0, 0, mpuProgram | 0x17u);
  mpu.writeRegister(0, 5, 0, 0, 0x1u);
  mpu.writeRegister(0, 5, 0, 1, 0x3u);
  mpu.writeRegister(0, 1, 0, 0, 0x1u);
  mpuCpu.reset();
  mpuCpu.attachMemory(mpuMemory);
  mpuCpu.state().setReg(1, mpuProgram + 0x100u);
  mpuCpu.state().setReg(15, mpuProgram);
  assert(mpuCpu.state().mode() == NDSARM9State::Mode::Supervisor);
  assert(mpuCpu.step() == 3u);
  assert(mpuCpu.state().mode() == NDSARM9State::Mode::Abort);
  assert(mpuCpu.state().reg(14) == mpuProgram + 8u);
  assert(mpuCpu.state().reg(15) == 0x10u);

  // Extended ARM946E-S AP encodings add privileged/user read-only
  // permissions. Standard-register reads expose their low two-bit form.
  mpu.reset();
  mpu.writeRegister(0, 6, 0, 0, mpuProgram | 0x17u);
  mpu.writeRegister(0, 5, 0, 2, 0x5u); // AP0=0101: privileged read-only
  mpu.writeRegister(0, 1, 0, 0, 0x1u);
  assert(mpu.checkAccess(mpuProgram, false, false, true));
  assert(!mpu.checkAccess(mpuProgram, true, false, true));
  assert(!mpu.checkAccess(mpuProgram, false, false, false));
  mpu.writeRegister(0, 5, 0, 2, 0x6u); // AP0=0110: user read-only too
  assert(mpu.checkAccess(mpuProgram, false, false, false));
  assert(!mpu.checkAccess(mpuProgram, true, false, false));
  assert(mpu.readRegister(0, 5, 0, 2) == 0x6u);
  assert(mpu.readRegister(0, 5, 0, 0) == 0x2u);

  // ARMv5TE signed halfword multiply: SMULBB multiplies the low
  // signed halfwords; SMLATT multiplies the high halfwords and accumulates.
  biosCpu.reset();
  biosCpu.state().setReg(1, 0x0000FFFEu); // -2
  biosCpu.state().setReg(2, 0x00000003u); // +3
  biosCpu.executeArmInstruction(0xE1630281u); // SMULBB r3, r1, r2
  assert(biosCpu.state().reg(3) == 0xFFFFFFFAu);
  biosCpu.state().setReg(1, 0xFFFE0004u); // high=-2, low=4
  biosCpu.state().setReg(2, 0x00050006u); // high=5, low=6
  biosCpu.state().setReg(4, 7u);
  biosCpu.executeArmInstruction(0xE10342E1u); // SMLATT r3, r1, r2, r4
  assert(biosCpu.state().reg(3) == 0xFFFFFFFDu); // (-2 * 5) + 7

  // SMLAxy sets sticky Q on signed accumulator overflow without changing
  // the arithmetic NZCV flags.
  biosCpu.state().setReg(1, 0x00007FFFu);
  biosCpu.state().setReg(2, 0x00007FFFu);
  biosCpu.state().setReg(4, 0x7FFFFFFFu);
  biosCpu.state().setCpsr(biosCpu.state().cpsr() & ~(1u << 27u));
  biosCpu.executeArmInstruction(0xE1034281u); // SMLABB r3, r1, r2, r4
  assert(biosCpu.state().reg(3) == 0xBFFF0000u); // low 32 bits, not saturated
  assert((biosCpu.state().cpsr() & (1u << 27u)) != 0u);

  // Remaining ARMv5TE DSP multiply families: SMULxy, SMLALxy,
  // SMULWy and SMLAWy. These also verify that R0 is a valid SMLA accumulator.
  biosCpu.reset();
  biosCpu.state().setReg(1, 0xFFFE0004u); // high=-2, low=4
  biosCpu.state().setReg(2, 0x00050006u); // high=5, low=6
  biosCpu.executeArmInstruction(0xE16302E1u); // SMULTT r3, r1, r2
  assert(biosCpu.state().reg(3) == 0xFFFFFFF6u);
  biosCpu.state().setReg(0, 3u);
  biosCpu.executeArmInstruction(0xE1030281u); // SMLABB r3, r1, r2, r0
  assert(biosCpu.state().reg(3) == 27u);
  biosCpu.state().setReg(4, 0x00000002u);
  biosCpu.state().setReg(5, 0x00000003u);
  biosCpu.state().setReg(6, 0x00000001u);
  biosCpu.state().setReg(7, 0u);
  biosCpu.executeArmInstruction(0xE1476584u); // SMLALBB r7, r6, r5, r4
  assert(biosCpu.state().reg(6) == 7u);
  assert(biosCpu.state().reg(7) == 0u);

  // SMULWB returns the upper word of the signed 32x16 product.
  biosCpu.state().setReg(1, 0x00010000u);
  biosCpu.state().setReg(2, 0x00008000u); // signed low half = -32768
  biosCpu.executeArmInstruction(0xE12302A1u); // SMULWB r3, r1, r2
  assert(biosCpu.state().reg(3) == 0xFFFF8000u);
  biosCpu.state().setReg(4, 5u);
  biosCpu.executeArmInstruction(0xE1234281u); // SMLAWB r3, r1, r2, r4
  assert(biosCpu.state().reg(3) == 0xFFFF8005u);

  // Exercise every ARMv5TE halfword selector combination, not only BB/TT.
  // The selector bits are independent for Rm (bit 5) and Rs (bit 6).
  biosCpu.reset();
  biosCpu.state().setReg(1, 0xFFFE0003u); // high=-2, low=+3
  biosCpu.state().setReg(2, 0x00050007u); // high=+5, low=+7
  biosCpu.executeArmInstruction(0xE1630281u); // SMULBB r3, r1, r2
  assert(biosCpu.state().reg(3) == 21u);
  biosCpu.executeArmInstruction(0xE16302A1u); // SMULTB r3, r1, r2
  assert(biosCpu.state().reg(3) == 0xFFFFFFF2u);
  biosCpu.executeArmInstruction(0xE16302C1u); // SMULBT r3, r1, r2
  assert(biosCpu.state().reg(3) == 15u);
  biosCpu.executeArmInstruction(0xE16302E1u); // SMULTT r3, r1, r2
  assert(biosCpu.state().reg(3) == 0xFFFFFFF6u);

  // SMLALxy must sign-extend the 16x16 product before adding the 64-bit
  // accumulator, including a negative product and a carry into the high word.
  biosCpu.state().setReg(4, 0x00000003u); // Rm low half = +3
  biosCpu.state().setReg(5, 0x0000FFFEu); // Rs low half = -2
  biosCpu.state().setReg(6, 0x00000002u); // accumulator low
  biosCpu.state().setReg(7, 0x00000000u); // accumulator high
  biosCpu.executeArmInstruction(0xE1476584u); // SMLALBB r7, r6, r5, r4
  assert(biosCpu.state().reg(6) == 0xFFFFFFFCu);
  assert(biosCpu.state().reg(7) == 0xFFFFFFFFu);

  // Undefined exceptions use the ARM9 high-vector base and state-sized LR.
  biosCpu.setExceptionBase(0xFFFF0000u);
  biosCpu.state().setReg(15, 0x200u);
  biosCpu.executeArmInstruction(0xEE000010u); // unsupported coprocessor op
  assert(biosCpu.state().mode() == NDSARM9State::Mode::Undefined);
  assert(biosCpu.state().reg(14) == 0x204u);
  assert(biosCpu.state().reg(15) == 0xFFFF0004u);

  assert(biosCpu.state().setCpsr(
      (biosCpu.state().cpsr() & ~NDSARM9State::kModeMask) |
      static_cast<uint32_t>(NDSARM9State::Mode::Supervisor) |
      NDSARM9State::kThumb));
  biosCpu.state().setReg(15, 0x300u);
  biosCpu.executeThumbInstruction(0xDE00u); // Undefined conditional encoding
  assert(biosCpu.state().mode() == NDSARM9State::Mode::Undefined);
  assert(biosCpu.state().reg(14) == 0x302u);
  assert(biosCpu.state().reg(15) == 0xFFFF0004u);

  // Unallocated unconditional ARM encodings are Undefined; BLX was
  // decoded earlier and remains a valid ARMv5T cond=1111 instruction.
  biosCpu.reset();
  biosCpu.setExceptionBase(0xFFFF0000u);
  biosCpu.state().setReg(15, 0x600u);
  biosCpu.executeArmInstruction(0xF3A00001u);
  assert(biosCpu.state().mode() == NDSARM9State::Mode::Undefined);
  assert(biosCpu.state().reg(14) == 0x604u);
  assert(biosCpu.state().reg(15) == 0xFFFF0004u);

  // Register-controlled ARM shifts cannot use PC as the shift amount.
  biosCpu.reset();
  biosCpu.setExceptionBase(0xFFFF0000u);
  biosCpu.state().setReg(15, 0x680u);
  biosCpu.executeArmInstruction(0xE1A00F11u); // MOV r0, r1, LSL r15
  assert(biosCpu.state().mode() == NDSARM9State::Mode::Undefined);
  assert(biosCpu.state().reg(14) == 0x684u);
  assert(biosCpu.state().reg(15) == 0xFFFF0004u);

  // ARMv5TE BKPT in both instruction sets enters Prefetch Abort.
  biosCpu.reset();
  biosCpu.setExceptionBase(0xFFFF0000u);
  biosCpu.state().setReg(15, 0x680u);
  biosCpu.executeArmInstruction(0xE1200070u); // BKPT #0
  assert(biosCpu.state().mode() == NDSARM9State::Mode::Abort);
  assert(biosCpu.state().reg(14) == 0x684u);
  assert(biosCpu.state().reg(15) == 0xFFFF000Cu);

  biosCpu.reset();
  biosCpu.setExceptionBase(0xFFFF0000u);
  assert(biosCpu.state().setCpsr(biosCpu.state().cpsr() |
                                 NDSARM9State::kThumb));
  biosCpu.state().setReg(15, 0x700u);
  biosCpu.executeThumbInstruction(0xBE42u); // BKPT #0x42
  assert(biosCpu.state().mode() == NDSARM9State::Mode::Abort);
  assert(biosCpu.state().reg(14) == 0x704u);
  assert(biosCpu.state().reg(15) == 0xFFFF000Cu);

  // ARM946E-S abort entry uses separate prefetch/data vectors and LR offsets.
  biosCpu.reset();
  biosCpu.setExceptionBase(0xFFFF0000u);
  biosCpu.enterPrefetchAbort(0x400u);
  assert(biosCpu.state().mode() == NDSARM9State::Mode::Abort);
  assert(biosCpu.state().reg(14) == 0x404u);
  assert(biosCpu.state().reg(15) == 0xFFFF000Cu);
  assert(biosCpu.lastStepFlushedPipeline());

  biosCpu.reset();
  biosCpu.setExceptionBase(0xFFFF0000u);
  biosCpu.enterDataAbort(0x500u);
  assert(biosCpu.state().mode() == NDSARM9State::Mode::Abort);
  assert(biosCpu.state().reg(14) == 0x508u);
  assert(biosCpu.state().reg(15) == 0xFFFF0010u);
  assert(biosCpu.lastStepFlushedPipeline());
  // Abort returns restore CPSR from SPSR and use the architected offsets.
  biosCpu.executeArmInstruction(0xE25EF008u); // DABT: SUBS pc,lr,#8
  assert(biosCpu.state().mode() == NDSARM9State::Mode::Supervisor);
  assert(biosCpu.state().reg(15) == 0x500u);

  biosCpu.reset();
  biosCpu.setExceptionBase(0xFFFF0000u);
  biosCpu.enterPrefetchAbort(0x400u);
  biosCpu.executeArmInstruction(0xE25EF004u); // PABT: SUBS pc,lr,#4
  assert(biosCpu.state().mode() == NDSARM9State::Mode::Supervisor);
  assert(biosCpu.state().reg(15) == 0x400u);

  // The MPU fault path records the exact faulting data address and access
  // class for diagnostics while taking the ARM946E-S Data Abort vector.
  NDSBus faultBus;
  NDSCP15 faultCp15;
  NDSARM9Memory faultMemory(faultBus, faultCp15);
  NDSARM9 faultCpu;
  faultCpu.attachCP15(faultCp15);
  faultCpu.attachMemory(faultMemory);
  constexpr uint32_t codeAddress = NDSBus::kMainRamBase;
  constexpr uint32_t deniedDataAddress = codeAddress + 0x1000u;
  faultBus.write32(NDSBus::Cpu::Arm9, codeAddress, 0xE5910000u); // LDR r0,[r1]
  faultCp15.writeRegister(0, 6, 0, 0,
                          codeAddress | (11u << 1u) | 1u); // 4 KiB region 0
  faultCp15.writeRegister(0, 5, 0, 2, 0x3u); // data AP=11
  faultCp15.writeRegister(0, 5, 0, 3, 0x3u); // instruction AP=11
  faultCp15.writeRegister(0, 1, 0, 0, 1u);   // enable MPU
  faultCpu.state().setReg(1, deniedDataAddress);
  faultCpu.state().setReg(15, codeAddress);
  assert(faultCpu.step() == 3u);
  assert(faultCpu.state().mode() == NDSARM9State::Mode::Abort);
  assert(faultCpu.state().reg(14) == codeAddress + 8u);
  assert(faultCpu.state().reg(15) == 0x10u);
  const auto abort = faultCpu.lastAbortInfo();
  assert(abort.valid && abort.address == deniedDataAddress);
  assert(!abort.instructionFetch && !abort.write);
  assert(faultCpu.state().reg(1) == deniedDataAddress); // base restored
  faultCpu.executeArmInstruction(0xE25EF008u); // SUBS pc,lr,#8
  assert(faultCpu.state().mode() == NDSARM9State::Mode::Supervisor);
  assert(faultCpu.state().reg(15) == codeAddress);

  // Prefetch Abort has LR=PC+4 and returns with SUBS pc,lr,#4.
  NDSARM9 prefetchCpu;
  prefetchCpu.setExceptionBase(0xFFFF0000u);
  prefetchCpu.enterPrefetchAbort(0x02001000u);
  assert(prefetchCpu.state().mode() == NDSARM9State::Mode::Abort);
  assert(prefetchCpu.state().reg(14) == 0x02001004u);
  assert(prefetchCpu.state().reg(15) == 0xFFFF000Cu);
  prefetchCpu.executeArmInstruction(0xE25EF004u); // SUBS pc,lr,#4
  assert(prefetchCpu.state().mode() == NDSARM9State::Mode::Supervisor);
  assert(prefetchCpu.state().reg(15) == 0x02001000u);

  // ARM946E-S uses the base-restored Data Abort model: if LDM has
  // already loaded Rn when a later beat aborts, Rn is restored.
  {
    NDSBus blockBus;
    NDSCP15 blockCp15;
    NDSARM9Memory blockMemory(blockBus, blockCp15);
    NDSARM9 blockCpu;
    blockCpu.attachCP15(blockCp15);
    blockCpu.attachMemory(blockMemory);
    constexpr uint32_t blockCode = NDSBus::kMainRamBase + 0x200u;
    constexpr uint32_t blockBase = NDSBus::kMainRamBase + 0x0FF8u;
    blockBus.write32(NDSBus::Cpu::Arm9, blockCode, 0xE8900007u); // LDMIA r0,{r0-r2}
    blockBus.write32(NDSBus::Cpu::Arm9, blockBase, 0x11111111u);
    blockBus.write32(NDSBus::Cpu::Arm9, blockBase + 4u, 0x22222222u);
    blockCp15.writeRegister(0, 6, 0, 0,
                            NDSBus::kMainRamBase | (11u << 1u) | 1u);
    blockCp15.writeRegister(0, 5, 0, 2, 0x3u);
    blockCp15.writeRegister(0, 5, 0, 3, 0x3u);
    blockCp15.writeRegister(0, 1, 0, 0, 1u);
    blockCpu.state().setReg(0, blockBase);
    blockCpu.state().setReg(1, 0u);
    blockCpu.state().setReg(2, 0x33333333u);
    blockCpu.state().setReg(15, blockCode);
    assert(blockCpu.step() == 3u);
    assert(blockCpu.state().mode() == NDSARM9State::Mode::Abort);
    assert(blockCpu.state().reg(0) == blockBase);
    assert(blockCpu.state().reg(1) == 0x22222222u);
    assert(blockCpu.state().reg(2) == 0x33333333u);
    assert(blockCpu.lastAbortInfo().address == blockBase + 8u);
  }

  // The same base-restored rule applies to Thumb LDMIA when its base is
  // present in the register list.
  {
    NDSBus blockBus;
    NDSCP15 blockCp15;
    NDSARM9Memory blockMemory(blockBus, blockCp15);
    NDSARM9 blockCpu;
    blockCpu.attachCP15(blockCp15);
    blockCpu.attachMemory(blockMemory);
    constexpr uint32_t blockCode = NDSBus::kMainRamBase + 0x300u;
    constexpr uint32_t blockBase = NDSBus::kMainRamBase + 0x0FF8u;
    blockBus.write32(NDSBus::Cpu::Arm9, blockCode, 0x0000C807u); // LDMIA r0!,{r0-r2}
    blockBus.write32(NDSBus::Cpu::Arm9, blockBase, 0x44444444u);
    blockBus.write32(NDSBus::Cpu::Arm9, blockBase + 4u, 0x55555555u);
    blockCp15.writeRegister(0, 6, 0, 0,
                            NDSBus::kMainRamBase | (11u << 1u) | 1u);
    blockCp15.writeRegister(0, 5, 0, 2, 0x3u);
    blockCp15.writeRegister(0, 5, 0, 3, 0x3u);
    blockCp15.writeRegister(0, 1, 0, 0, 1u);
    blockCpu.state().setCpsr(
        static_cast<uint32_t>(NDSARM9State::Mode::Supervisor) |
        NDSARM9State::kThumb);
    blockCpu.state().setReg(0, blockBase);
    blockCpu.state().setReg(1, 0u);
    blockCpu.state().setReg(2, 0x66666666u);
    blockCpu.state().setReg(15, blockCode);
    assert(blockCpu.step() == 3u);
    assert(blockCpu.state().mode() == NDSARM9State::Mode::Abort);
    assert(blockCpu.state().reg(0) == blockBase);
    assert(blockCpu.state().reg(1) == 0x55555555u);
    assert(blockCpu.state().reg(2) == 0x66666666u);
    assert(blockCpu.lastAbortInfo().address == blockBase + 8u);
  }

  // A denied store must be reported as a write Data Abort, with the
  // precise failing address retained independently from the exception LR.
  {
    NDSBus storeBus;
    NDSCP15 storeCp15;
    NDSARM9Memory storeMemory(storeBus, storeCp15);
    NDSARM9 storeCpu;
    storeCpu.attachCP15(storeCp15);
    storeCpu.attachMemory(storeMemory);
    constexpr uint32_t storeCode = NDSBus::kMainRamBase + 0x400u;
    constexpr uint32_t deniedStore = NDSBus::kMainRamBase + 0x1000u;
    storeBus.write32(NDSBus::Cpu::Arm9, storeCode, 0xE5810000u); // STR r0,[r1]
    storeCp15.writeRegister(0, 6, 0, 0,
                            NDSBus::kMainRamBase | (11u << 1u) | 1u);
    storeCp15.writeRegister(0, 5, 0, 2, 0x3u);
    storeCp15.writeRegister(0, 5, 0, 3, 0x3u);
    storeCp15.writeRegister(0, 1, 0, 0, 1u);
    storeCpu.state().setReg(0, 0xDEADBEEFu);
    storeCpu.state().setReg(1, deniedStore);
    storeCpu.state().setReg(15, storeCode);
    assert(storeCpu.step() == 3u);
    const auto storeAbort = storeCpu.lastAbortInfo();
    assert(storeCpu.state().mode() == NDSARM9State::Mode::Abort);
    assert(storeAbort.valid && storeAbort.address == deniedStore);
    assert(!storeAbort.instructionFetch && storeAbort.write);
    assert(storeCpu.state().reg(14) == storeCode + 8u);
    assert(storeBus.read32(NDSBus::Cpu::Arm9, deniedStore) == 0u);
  }

  // SUBS pc,lr,#8 must restore a Thumb SPSR as well as an ARM SPSR.
  {
    NDSARM9 returnCpu;
    returnCpu.setExceptionBase(0xFFFF0000u);
    assert(returnCpu.state().setCpsr(
        static_cast<uint32_t>(NDSARM9State::Mode::Supervisor) |
        NDSARM9State::kThumb));
    returnCpu.state().setReg(15, 0x1236u);
    returnCpu.enterDataAbort(0x1236u);
    assert(returnCpu.state().mode() == NDSARM9State::Mode::Abort);
    assert((returnCpu.state().cpsr() & NDSARM9State::kThumb) == 0u);
    returnCpu.executeArmInstruction(0xE25EF008u); // SUBS pc,lr,#8
    assert(returnCpu.state().mode() == NDSARM9State::Mode::Supervisor);
    assert((returnCpu.state().cpsr() & NDSARM9State::kThumb) != 0u);
    assert(returnCpu.state().reg(15) == 0x1236u);
  }

  // CP15 WFI stalls fetch until an interrupt line arrives, then normal
  // exception sampling takes over without losing the sequential PC.
  NDSBus wfiBus;
  NDSCP15 wfiCp15;
  NDSARM9Memory wfiMemory(wfiBus, wfiCp15);
  NDSARM9 wfiCpu;
  wfiCpu.attachCP15(wfiCp15);
  wfiCpu.attachMemory(wfiMemory);
  constexpr uint32_t wfiAddress = NDSBus::kMainRamBase + 0x100u;
  wfiBus.write32(NDSBus::Cpu::Arm9, wfiAddress, 0xEE070F90u); // MCR p15,c7,c0,4
  wfiCpu.state().setCpsr(
      static_cast<uint32_t>(NDSARM9State::Mode::Supervisor));
  wfiCpu.state().setReg(15, wfiAddress);
  assert(wfiCpu.step() == 1u);
  assert(wfiCpu.state().reg(15) == wfiAddress + 4u);
  assert(wfiCpu.step() == 1u); // still asleep; no instruction fetch
  assert(wfiCpu.state().reg(15) == wfiAddress + 4u);
  wfiCpu.setIrqLine(true);
  assert(wfiCpu.step() == 3u);
  assert(wfiCpu.state().mode() == NDSARM9State::Mode::Irq);
  assert(wfiCpu.state().reg(15) == 0x18u);
  assert(wfiCpu.state().reg(14) == wfiAddress + 8u);
}

#include "emulators/cpu/nds_arm7/NDSARM7.hh"

#include <array>
#include <cassert>
#include <cstdint>

int main() {
  NDSBus bus;
  NDSInterruptController interrupts;
  NDSARM7 arm7(bus, &interrupts);
  arm7.reset(NDSBus::kMainRamBase);

  // MOV r0, #0x5A; STR r0, [r1]; B .
  bus.write32(NDSBus::Cpu::Arm7, NDSBus::kMainRamBase, 0xE3A0005Au);
  bus.write32(NDSBus::Cpu::Arm7, NDSBus::kMainRamBase + 4u, 0xE5810000u);
  bus.write32(NDSBus::Cpu::Arm7, NDSBus::kMainRamBase + 8u, 0xEAFFFFFEu);
  arm7.core().setReg(1, NDSBus::kMainRamBase + 0x100u);

  assert(arm7.step() >= 1u);
  assert(arm7.core().reg(0) == 0x5Au);
  assert(arm7.step() >= 1u);
  assert(bus.read32(NDSBus::Cpu::Arm7, NDSBus::kMainRamBase + 0x100u) ==
         0x5Au);
  assert(arm7.step() >= 1u);
  assert(arm7.core().reg(ARM7TDMI::kPc) == NDSBus::kMainRamBase + 8u);

  // The DS interrupt controller drives the ARM7 IRQ input at an instruction
  // boundary when IME, IE and IF all permit the request.
  interrupts.reset();
  interrupts.setIme(NDSInterruptController::Cpu::Arm7, 1u);
  interrupts.setIe(NDSInterruptController::Cpu::Arm7, 1u << 3u);
  interrupts.request(NDSInterruptController::Cpu::Arm7, 1u << 3u);
  arm7.core().setCpsr(arm7.core().cpsr() & ~ARM7TDMI::kFlagI);
  assert(arm7.step() >= 1u);
  assert(arm7.core().mode() == ARM7TDMI::Mode::kIrq);
  assert(arm7.core().reg(ARM7TDMI::kPc) == 0x18u);

  // The ARM7 can start at its user-supplied 16 KiB BIOS mapping at address 0.
  std::array<uint8_t, 16u * 1024u> bios{};
  const uint32_t biosProgram[] = {
      0xE3A0005Au, // MOV r0, #0x5A
      0xE5810000u, // STR r0, [r1]
      0xEAFFFFFEu  // B .
  };
  for (unsigned word = 0; word < 3u; ++word) {
    for (unsigned byte = 0; byte < 4u; ++byte)
      bios[word * 4u + byte] =
          static_cast<uint8_t>(biosProgram[word] >> (byte * 8u));
  }
  assert(bus.loadBios(NDSBus::Cpu::Arm7, bios.data(), bios.size()));
  arm7.reset();
  arm7.core().setReg(1, NDSBus::kMainRamBase + 0x104u);
  assert(arm7.step() >= 1u);
  assert(arm7.core().reg(0) == 0x5Au);
  assert(arm7.step() >= 1u);
  assert(bus.read32(NDSBus::Cpu::Arm7, NDSBus::kMainRamBase + 0x104u) ==
         0x5Au);

  // ARM7TDMI LDM^ restores the saved processor state when PC is in the list.
  auto& core = arm7.core();
  const uint32_t irqMode =
      (core.cpsr() & ~ARM7TDMI::kModeMask) |
      static_cast<uint32_t>(ARM7TDMI::Mode::kIrq);
  core.setCpsr(irqMode);
  core.setSpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kUser) |
               ARM7TDMI::kFlagT);
  bus.write32(NDSBus::Cpu::Arm7, NDSBus::kMainRamBase + 0x200u,
              0xCAFEBABEu);
  bus.write32(NDSBus::Cpu::Arm7, NDSBus::kMainRamBase + 0x204u,
              0x00001235u);
  core.setReg(0, NDSBus::kMainRamBase + 0x200u);
  core.executeArmInstruction(0xE8F08100u); // LDMIA r0, {r8, pc}^
  assert(core.mode() == ARM7TDMI::Mode::kUser);
  assert(core.thumbState());
  assert(core.reg(8) == 0xCAFEBABEu);
  assert(core.reg(ARM7TDMI::kPc) == 0x1234u);
  assert(core.lastStepFlushedPipeline());

  // Data and prefetch aborts enter Abort mode with distinct architectural
  // return offsets and vectors. Exception return restores the saved T bit.
  core.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  core.enterDataAbort(0x100u);
  assert(core.mode() == ARM7TDMI::Mode::kAbort);
  assert(core.reg(ARM7TDMI::kPc) == 0x10u);
  assert(core.reg(ARM7TDMI::kLr) == 0x108u);
  assert(core.lastStepFlushedPipeline());
  core.setSpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kUser) |
               ARM7TDMI::kFlagT);
  core.setReg(ARM7TDMI::kLr, 0x205u);
  core.returnFromException();
  assert(core.mode() == ARM7TDMI::Mode::kUser);
  assert(core.thumbState());
  assert(core.reg(ARM7TDMI::kPc) == 0x204u);

  core.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  core.enterPrefetchAbort(0x200u);
  assert(core.mode() == ARM7TDMI::Mode::kAbort);
  assert(core.reg(ARM7TDMI::kPc) == 0x0Cu);
  assert(core.reg(ARM7TDMI::kLr) == 0x204u);
  assert(core.lastStepFlushedPipeline());

  // Reserved Thumb conditional encoding raises Undefined instead of escaping
  // the emulation loop as a host-side decoder exception.
  core.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor) |
               ARM7TDMI::kFlagT);
  core.setReg(ARM7TDMI::kPc, 0x300u);
  core.executeThumbInstruction(0xDE00u);
  assert(core.mode() == ARM7TDMI::Mode::kUndefined);
  assert(!core.thumbState());
  assert(core.reg(ARM7TDMI::kPc) == 0x04u);
  assert(core.reg(ARM7TDMI::kLr) == 0x302u);
  assert(core.lastStepFlushedPipeline());

  // Invalid guest instruction forms trap as Undefined rather than throwing
  // C++ exceptions out of the CPU core.
  core.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  core.setReg(ARM7TDMI::kPc, 0x900u);
  core.executeArmInstruction(0xE0000090u); // MUL r0, r0, r0 (Rd == Rm)
  assert(core.mode() == ARM7TDMI::Mode::kUndefined);
  assert(core.reg(ARM7TDMI::kPc) == 0x04u);
  assert(core.reg(ARM7TDMI::kLr) == 0x904u);

  core.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor) |
               ARM7TDMI::kFlagT);
  core.setReg(ARM7TDMI::kPc, 0xA00u);
  core.executeThumbInstruction(0xB400u); // PUSH {} is an empty list
  assert(core.mode() == ARM7TDMI::Mode::kUndefined);
  assert(core.reg(ARM7TDMI::kPc) == 0x04u);
  assert(core.reg(ARM7TDMI::kLr) == 0xA02u);

  // ARMv4T reserves the unconditional ARM condition field (unlike ARMv5T
  // BLX); such an opcode must enter Undefined rather than being skipped.
  core.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  core.setReg(ARM7TDMI::kPc, 0x500u);
  core.executeArmInstruction(0xF3A00001u);
  assert(core.mode() == ARM7TDMI::Mode::kUndefined);
  assert(core.reg(ARM7TDMI::kPc) == 0x04u);
  assert(core.reg(ARM7TDMI::kLr) == 0x504u);
  assert(core.lastStepFlushedPipeline());

  // Privileged SPSR operations from User mode are architectural Undefined
  // exceptions, not host-side logic errors.
  core.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kUser));
  core.setReg(ARM7TDMI::kPc, 0x600u);
  core.executeArmInstruction(0xE14F1000u); // MRS r1, SPSR
  assert(core.mode() == ARM7TDMI::Mode::kUndefined);
  assert(core.reg(ARM7TDMI::kPc) == 0x04u);
  assert(core.reg(ARM7TDMI::kLr) == 0x604u);

  core.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kUser));
  core.setReg(ARM7TDMI::kPc, 0x700u);
  core.executeArmInstruction(0xE168F000u); // MSR SPSR_f, r0
  assert(core.mode() == ARM7TDMI::Mode::kUndefined);
  assert(core.reg(ARM7TDMI::kPc) == 0x04u);
  assert(core.reg(ARM7TDMI::kLr) == 0x704u);

  core.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kUser));
  core.setReg(ARM7TDMI::kPc, 0x800u);
  core.executeArmInstruction(0xE1B0F000u); // MOVS pc, r0
  assert(core.mode() == ARM7TDMI::Mode::kUndefined);
  assert(core.reg(ARM7TDMI::kPc) == 0x04u);
  assert(core.reg(ARM7TDMI::kLr) == 0x804u);
}

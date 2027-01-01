#include "emulators/cpu/nds_arm7/NDSARM7.hh"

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
}

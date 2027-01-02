#include "emulators/cpu/nds_arm9_state/NDSARM9State.hh"

#include <cassert>
#include <cstdint>

int main() {
  NDSARM9State cpu;
  assert(cpu.mode() == NDSARM9State::Mode::Supervisor);
  assert((cpu.cpsr() & (NDSARM9State::kFlagI | NDSARM9State::kFlagF)) ==
         (NDSARM9State::kFlagI | NDSARM9State::kFlagF));

  cpu.setReg(8, 0x88u);
  cpu.setReg(13, 0x1300u);
  cpu.setReg(14, 0x1400u);
  assert(cpu.setSpsr(0xA000001Fu));

  uint32_t value = (cpu.cpsr() & ~NDSARM9State::kModeMask) | 0x11u;
  assert(cpu.setCpsr(value));
  assert(cpu.reg(8) == 0u);
  cpu.setReg(8, 0xF8u);
  cpu.setReg(13, 0xF130u);
  assert(cpu.setSpsr(0xF0000011u));

  value = (cpu.cpsr() & ~NDSARM9State::kModeMask) | 0x13u;
  assert(cpu.setCpsr(value));
  assert(cpu.reg(8) == 0x88u);
  assert(cpu.reg(13) == 0x1300u);
  assert(cpu.spsr() == 0xA000001Fu);

  value = cpu.cpsr() | NDSARM9State::kThumb;
  assert(cpu.setCpsr(value));
  const uint32_t savedCpsr = cpu.cpsr();
  cpu.enterIrq(0x02000104u);
  assert(cpu.mode() == NDSARM9State::Mode::Irq);
  assert(cpu.reg(14) == 0x02000104u);
  assert(cpu.reg(15) == 0x18u);
  assert(cpu.spsr() == savedCpsr);
  assert((cpu.cpsr() & NDSARM9State::kFlagI) != 0u);
  assert((cpu.cpsr() & NDSARM9State::kThumb) == 0u);

  value = (cpu.cpsr() & ~NDSARM9State::kModeMask) | 0x13u;
  assert(cpu.setCpsr(value));
  assert(cpu.reg(13) == 0x1300u);
  assert(cpu.reg(14) == 0x1400u);

  // FIQ has its own r8-r14 bank and masks both IRQ and FIQ on entry.
  cpu.setReg(8, 0x88u);
  const uint32_t beforeFiq = cpu.cpsr() & ~NDSARM9State::kFlagI;
  assert(cpu.setCpsr(beforeFiq));
  cpu.enterFiq(0x02000200u);
  assert(cpu.mode() == NDSARM9State::Mode::Fiq);
  assert(cpu.reg(8) == 0xF8u);
  assert(cpu.reg(14) == 0x02000200u);
  assert(cpu.reg(15) == 0x1Cu);
  assert(cpu.spsr() == beforeFiq);
  assert((cpu.cpsr() & (NDSARM9State::kFlagI | NDSARM9State::kFlagF)) ==
         (NDSARM9State::kFlagI | NDSARM9State::kFlagF));

  value = (cpu.cpsr() & ~NDSARM9State::kModeMask) | 0x13u;
  assert(cpu.setCpsr(value));
  assert(cpu.reg(8) == 0x88u);
  assert(cpu.reg(13) == 0x1300u);

  // Software interrupt and abort exceptions use their architectural vectors.
  cpu.enterSoftwareInterrupt(0x02000300u);
  assert(cpu.mode() == NDSARM9State::Mode::Supervisor);
  assert(cpu.reg(15) == 0x08u);
  cpu.enterDataAbort(0x02000400u);
  assert(cpu.mode() == NDSARM9State::Mode::Abort);
  assert(cpu.reg(15) == 0x10u);
  assert(cpu.reg(14) == 0x02000400u);

  value = (cpu.cpsr() & ~NDSARM9State::kModeMask) | 0x1Fu;
  assert(cpu.setCpsr(value));
  assert(!cpu.setSpsr(0u));
  assert(!cpu.setCpsr((cpu.cpsr() & ~NDSARM9State::kModeMask) | 0u));

  cpu.reset();
  assert(cpu.reg(15) == 0u);
  assert(cpu.mode() == NDSARM9State::Mode::Supervisor);
}

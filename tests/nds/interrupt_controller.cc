#include "emulators/interrupt_controller/nds_interrupt_controller/NDSInterruptController.hh"

#include <cassert>
#include <cstdint>

int main() {
  using Cpu = NDSInterruptController::Cpu;
  NDSInterruptController irq;

  constexpr uint32_t kVBlank = 1u << 0u;
  constexpr uint32_t kTimer0 = 1u << 3u;

  assert(!irq.irqLine(Cpu::Arm9));
  irq.setIe(Cpu::Arm9, kVBlank | kTimer0);
  irq.request(Cpu::Arm9, kVBlank);
  assert(irq.flags(Cpu::Arm9) == kVBlank);
  assert(!irq.irqLine(Cpu::Arm9));  // IME is disabled after reset.

  irq.setIme(Cpu::Arm9, 1u);
  assert(irq.irqLine(Cpu::Arm9));
  irq.request(Cpu::Arm7, kTimer0);
  assert(!irq.irqLine(Cpu::Arm7));  // CPU interrupt state is independent.

  irq.setIe(Cpu::Arm7, kTimer0);
  irq.setIme(Cpu::Arm7, 1u);
  assert(irq.irqLine(Cpu::Arm7));

  irq.writeRegister(Cpu::Arm9, NDSInterruptController::kIfAddress, kVBlank);
  assert(irq.flags(Cpu::Arm9) == 0u);
  assert(!irq.irqLine(Cpu::Arm9));

  irq.writeRegister(Cpu::Arm7, NDSInterruptController::kIeAddress, 0u);
  assert(!irq.irqLine(Cpu::Arm7));
  assert(irq.flags(Cpu::Arm7) == kTimer0);

  irq.reset();
  assert(irq.ime(Cpu::Arm9) == 0u);
  assert(irq.ie(Cpu::Arm7) == 0u);
  assert(irq.flags(Cpu::Arm7) == 0u);
  return 0;
}

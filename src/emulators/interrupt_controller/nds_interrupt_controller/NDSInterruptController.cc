#include "emulators/interrupt_controller/nds_interrupt_controller/NDSInterruptController.hh"

#include <cstddef>

std::size_t NDSInterruptController::index(Cpu cpu) {
  return static_cast<std::size_t>(cpu);
}

void NDSInterruptController::reset() { registers_ = {}; }

uint32_t NDSInterruptController::ime(Cpu cpu) const {
  return registers_[index(cpu)].ime;
}

uint32_t NDSInterruptController::ie(Cpu cpu) const {
  return registers_[index(cpu)].ie;
}

uint32_t NDSInterruptController::flags(Cpu cpu) const {
  return registers_[index(cpu)].flags;
}

bool NDSInterruptController::irqLine(Cpu cpu) const {
  const auto& regs = registers_[index(cpu)];
  return (regs.ime & 1u) != 0u && (regs.ie & regs.flags) != 0u;
}

void NDSInterruptController::setIme(Cpu cpu, uint32_t value) {
  registers_[index(cpu)].ime = value & 1u;
}

void NDSInterruptController::setIe(Cpu cpu, uint32_t value) {
  registers_[index(cpu)].ie = value;
}

void NDSInterruptController::request(Cpu cpu, uint32_t mask) {
  registers_[index(cpu)].flags |= mask;
}

void NDSInterruptController::acknowledge(Cpu cpu, uint32_t mask) {
  registers_[index(cpu)].flags &= ~mask;
}

uint32_t NDSInterruptController::readRegister(Cpu cpu,
                                               uint32_t address) const {
  switch (address) {
    case kImeAddress:
      return ime(cpu);
    case kIeAddress:
      return ie(cpu);
    case kIfAddress:
      return flags(cpu);
    default:
      return 0xFFFFFFFFu;
  }
}

void NDSInterruptController::writeRegister(Cpu cpu, uint32_t address,
                                           uint32_t value) {
  switch (address) {
    case kImeAddress:
      setIme(cpu, value);
      break;
    case kIeAddress:
      setIe(cpu, value);
      break;
    case kIfAddress:
      acknowledge(cpu, value);
      break;
    default:
      break;
  }
}

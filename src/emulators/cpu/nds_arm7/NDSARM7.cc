#include "emulators/cpu/nds_arm7/NDSARM7.hh"

NDSARM7::NDSARM7(NDSBus& bus, NDSInterruptController* interrupts)
    : bus_(bus), interrupts_(interrupts) {
  core_.setMemoryCallbacks(
      [this](uint32_t address) { return bus_.read8(NDSBus::Cpu::Arm7, address); },
      [this](uint32_t address) {
        return bus_.read32(NDSBus::Cpu::Arm7, address);
      },
      [this](uint32_t address, uint8_t value) {
        bus_.write8(NDSBus::Cpu::Arm7, address, value);
      },
      [this](uint32_t address, uint32_t value) {
        bus_.write32(NDSBus::Cpu::Arm7, address, value);
      },
      [this](uint32_t address) {
        return bus_.read16(NDSBus::Cpu::Arm7, address);
      },
      [this](uint32_t address, uint16_t value) {
        bus_.write16(NDSBus::Cpu::Arm7, address, value);
      });
  reset();
}

void NDSARM7::attachInterruptController(
    NDSInterruptController& interrupts) {
  interrupts_ = &interrupts;
  core_.setIrqLine(interrupts_->irqLine(NDSInterruptController::Cpu::Arm7));
}

void NDSARM7::reset(uint32_t entryPoint) {
  core_.reset();
  core_.setReg(ARM7TDMI::kPc, entryPoint);
}

unsigned NDSARM7::step() {
  if (interrupts_ != nullptr) {
    core_.setIrqLine(interrupts_->irqLine(NDSInterruptController::Cpu::Arm7));
  }
  core_.step();
  return core_.lastStepCycles();
}

#include "emulators/cpu/nds_arm9_state/NDSARM9State.hh"

NDSARM9State::NDSARM9State() { reset(); }

bool NDSARM9State::validMode(uint32_t value) {
  switch (value & kModeMask) {
    case 0x10u: case 0x11u: case 0x12u: case 0x13u:
    case 0x17u: case 0x1Bu: case 0x1Fu: return true;
    default: return false;
  }
}

int NDSARM9State::bankIndex(Mode value) {
  switch (value) {
    case Mode::Fiq: return 0;
    case Mode::Irq: return 1;
    case Mode::Supervisor: return 2;
    case Mode::Abort: return 3;
    case Mode::Undefined: return 4;
    default: return -1;
  }
}

NDSARM9State::Mode NDSARM9State::mode() const {
  return static_cast<Mode>(cpsr_ & kModeMask);
}

void NDSARM9State::reset() {
  regs_.fill(0);
  userR8R12_.fill(0);
  fiqR8R12_.fill(0);
  for (auto& bank : bankedR13R14_) bank.fill(0);
  userR13R14_.fill(0);
  spsr_.fill(0);
  cpsr_ = static_cast<uint32_t>(Mode::Supervisor) | kFlagI | kFlagF;
}

void NDSARM9State::switchMode(Mode next) {
  const Mode previous = mode();
  if (previous == next) return;
  if (previous == Mode::Fiq) {
    for (unsigned i = 0; i < 5; ++i) fiqR8R12_[i] = regs_[8u + i];
  } else {
    for (unsigned i = 0; i < 5; ++i) userR8R12_[i] = regs_[8u + i];
  }

  const int oldBank = bankIndex(previous);
  if (oldBank >= 0) {
    bankedR13R14_[static_cast<unsigned>(oldBank)] = {regs_[13], regs_[14]};
  } else {
    userR13R14_ = {regs_[13], regs_[14]};
  }

  if (next == Mode::Fiq) {
    for (unsigned i = 0; i < 5; ++i) regs_[8u + i] = fiqR8R12_[i];
  } else {
    for (unsigned i = 0; i < 5; ++i) regs_[8u + i] = userR8R12_[i];
  }
  const int newBank = bankIndex(next);
  const auto bank = newBank >= 0
      ? bankedR13R14_[static_cast<unsigned>(newBank)] : userR13R14_;
  regs_[13] = bank[0];
  regs_[14] = bank[1];
  cpsr_ = (cpsr_ & ~kModeMask) | static_cast<uint32_t>(next);
}

uint32_t NDSARM9State::reg(unsigned index) const {
  return index < regs_.size() ? regs_[index] : 0u;
}

void NDSARM9State::setReg(unsigned index, uint32_t value) {
  if (index >= regs_.size()) return;
  regs_[index] = value;
  if (index >= 8u && index <= 12u && mode() != Mode::Fiq)
    userR8R12_[index - 8u] = value;
  if (index == 13u || index == 14u) {
    const int bank = bankIndex(mode());
    if (bank < 0) userR13R14_[index - 13u] = value;
    else bankedR13R14_[static_cast<unsigned>(bank)][index - 13u] = value;
  }
}

uint32_t NDSARM9State::userReg(unsigned index) const {
  if (index >= regs_.size()) return 0u;
  if (index >= 8u && index <= 12u && mode() == Mode::Fiq)
    return userR8R12_[index - 8u];
  if ((index == 13u || index == 14u) && bankIndex(mode()) >= 0)
    return userR13R14_[index - 13u];
  return regs_[index];
}

void NDSARM9State::setUserReg(unsigned index, uint32_t value) {
  if (index >= regs_.size()) return;
  if (index >= 8u && index <= 12u && mode() == Mode::Fiq) {
    userR8R12_[index - 8u] = value;
    return;
  }
  if ((index == 13u || index == 14u) && bankIndex(mode()) >= 0) {
    userR13R14_[index - 13u] = value;
    return;
  }
  setReg(index, value);
}

bool NDSARM9State::setCpsr(uint32_t value) {
  if (!validMode(value)) return false;
  switchMode(static_cast<Mode>(value & kModeMask));
  cpsr_ = value;
  return true;
}

uint32_t NDSARM9State::spsr() const {
  const int index = bankIndex(mode());
  return index < 0 ? 0u : spsr_[static_cast<unsigned>(index)];
}

bool NDSARM9State::setSpsr(uint32_t value) {
  const int index = bankIndex(mode());
  if (index < 0) return false;
  spsr_[static_cast<unsigned>(index)] = value;
  return true;
}

void NDSARM9State::enterException(Mode target, uint32_t vector,
                                  uint32_t returnAddress, bool maskFiq) {
  const uint32_t saved = cpsr_;
  switchMode(target);
  setSpsr(saved);
  setReg(14, returnAddress);
  cpsr_ = (saved & ~(kModeMask | kThumb)) |
          static_cast<uint32_t>(target) | kFlagI;
  if (maskFiq) cpsr_ |= kFlagF;
  setReg(15, vector);
}

void NDSARM9State::enterUndefined(uint32_t returnAddress) {
  enterException(Mode::Undefined, 0x04u, returnAddress, false);
}
void NDSARM9State::enterSoftwareInterrupt(uint32_t returnAddress) {
  enterException(Mode::Supervisor, 0x08u, returnAddress, false);
}
void NDSARM9State::enterPrefetchAbort(uint32_t returnAddress) {
  enterException(Mode::Abort, 0x0Cu, returnAddress, false);
}
void NDSARM9State::enterDataAbort(uint32_t returnAddress) {
  enterException(Mode::Abort, 0x10u, returnAddress, false);
}
void NDSARM9State::enterIrq(uint32_t returnAddress) {
  enterException(Mode::Irq, 0x18u, returnAddress, false);
}
void NDSARM9State::enterFiq(uint32_t returnAddress) {
  enterException(Mode::Fiq, 0x1Cu, returnAddress, true);
}

#include "emulators/cpu/ARM7TDMI/ARM7TDMI.hh"

#include <algorithm>
#include <stdexcept>

ARM7TDMI::ARM7TDMI() { reset(); }

void ARM7TDMI::reset() {
  registers_.fill(0);
  userR8R14_.fill(0);
  fiqR8R14_.fill(0);
  exceptionBanks_.fill({});
  cpsr_ = static_cast<uint32_t>(Mode::kSupervisor) | kFlagI | kFlagF;
}

bool ARM7TDMI::isValidMode(Mode mode) {
  switch (mode) {
    case Mode::kUser:
    case Mode::kFiq:
    case Mode::kIrq:
    case Mode::kSupervisor:
    case Mode::kAbort:
    case Mode::kUndefined:
    case Mode::kSystem:
      return true;
  }
  return false;
}

std::size_t ARM7TDMI::exceptionBankIndex(Mode mode) {
  switch (mode) {
    case Mode::kFiq:
      return 0;
    case Mode::kIrq:
      return 1;
    case Mode::kSupervisor:
      return 2;
    case Mode::kAbort:
      return 3;
    case Mode::kUndefined:
      return 4;
    case Mode::kUser:
    case Mode::kSystem:
      break;
  }
  throw std::logic_error("ARM7TDMI mode has no exception bank");
}

void ARM7TDMI::saveCurrentBank() {
  const Mode currentMode = mode();
  if (currentMode == Mode::kFiq) {
    std::copy(registers_.begin() + 8, registers_.begin() + 15,
              fiqR8R14_.begin());
    return;
  }

  std::copy(registers_.begin() + 8, registers_.begin() + 13,
            userR8R14_.begin());
  if (currentMode == Mode::kUser || currentMode == Mode::kSystem) {
    userR8R14_[5] = registers_[kSp];
    userR8R14_[6] = registers_[kLr];
    return;
  }

  auto& bank = exceptionBanks_[exceptionBankIndex(currentMode)];
  bank.r13r14 = {registers_[kSp], registers_[kLr]};
}

void ARM7TDMI::loadBank(Mode targetMode) {
  if (targetMode == Mode::kFiq) {
    std::copy(fiqR8R14_.begin(), fiqR8R14_.end(), registers_.begin() + 8);
    return;
  }

  std::copy(userR8R14_.begin(), userR8R14_.begin() + 5,
            registers_.begin() + 8);
  if (!isValidMode(targetMode) || targetMode == Mode::kUser ||
      targetMode == Mode::kSystem) {
    registers_[kSp] = userR8R14_[5];
    registers_[kLr] = userR8R14_[6];
    return;
  }

  const auto& bank = exceptionBanks_[exceptionBankIndex(targetMode)];
  registers_[kSp] = bank.r13r14[0];
  registers_[kLr] = bank.r13r14[1];
}

uint32_t ARM7TDMI::reg(std::size_t index) const {
  if (index >= registers_.size()) {
    throw std::out_of_range("ARM7TDMI register index out of range");
  }
  return registers_[index];
}

void ARM7TDMI::setReg(std::size_t index, uint32_t value) {
  if (index >= registers_.size()) {
    throw std::out_of_range("ARM7TDMI register index out of range");
  }
  registers_[index] = value;
}

void ARM7TDMI::setCpsr(uint32_t value) {
  const Mode targetMode = static_cast<Mode>(value & kModeMask);
  if (!isValidMode(targetMode)) {
    throw std::invalid_argument("ARM7TDMI CPSR contains an invalid mode");
  }

  if (targetMode != mode()) {
    saveCurrentBank();
    loadBank(targetMode);
  }
  cpsr_ = value;
}

bool ARM7TDMI::hasSpsr() const {
  return mode() != Mode::kUser && mode() != Mode::kSystem;
}

uint32_t ARM7TDMI::spsr() const {
  if (!hasSpsr()) {
    throw std::logic_error("ARM7TDMI user/system mode has no SPSR");
  }
  return exceptionBanks_[exceptionBankIndex(mode())].spsr;
}

void ARM7TDMI::setSpsr(uint32_t value) {
  if (!hasSpsr()) {
    throw std::logic_error("ARM7TDMI user/system mode has no SPSR");
  }
  exceptionBanks_[exceptionBankIndex(mode())].spsr = value;
}

void ARM7TDMI::enterException(Mode targetMode, uint32_t vectorAddress,
                              uint32_t returnAddress) {
  if (!isValidMode(targetMode) || targetMode == Mode::kUser ||
      targetMode == Mode::kSystem) {
    throw std::invalid_argument("ARM7TDMI exception target must be a valid privileged mode");
  }

  exceptionBanks_[exceptionBankIndex(targetMode)].spsr = cpsr_;

  uint32_t exceptionCpsr =
      (cpsr_ & ~(kModeMask | kFlagT)) | static_cast<uint32_t>(targetMode) |
      kFlagI;
  if (targetMode == Mode::kFiq) {
    exceptionCpsr |= kFlagF;
  }

  setCpsr(exceptionCpsr);
  registers_[kLr] = returnAddress;
  registers_[kPc] = vectorAddress;
}

void ARM7TDMI::returnFromException() {
  if (!hasSpsr()) {
    throw std::logic_error("ARM7TDMI exception return requires an SPSR");
  }

  const uint32_t savedStatus = spsr();
  const uint32_t returnAddress = registers_[kLr];
  setCpsr(savedStatus);

  const uint32_t alignmentMask = thumbState() ? ~1u : ~3u;
  registers_[kPc] = returnAddress & alignmentMask;
}

void ARM7TDMI::setNz(uint32_t value) {
  cpsr_ &= ~(kFlagN | kFlagZ);
  if ((value & 0x80000000u) != 0) cpsr_ |= kFlagN;
  if (value == 0) cpsr_ |= kFlagZ;
}

void ARM7TDMI::setCarry(bool value) {
  cpsr_ = value ? (cpsr_ | kFlagC) : (cpsr_ & ~kFlagC);
}

void ARM7TDMI::setOverflow(bool value) {
  cpsr_ = value ? (cpsr_ | kFlagV) : (cpsr_ & ~kFlagV);
}

bool ARM7TDMI::conditionPassed(Condition condition) const {
  const bool n = flagN();
  const bool z = flagZ();
  const bool c = flagC();
  const bool v = flagV();

  switch (condition) {
    case kEQ:
      return z;
    case kNE:
      return !z;
    case kCS:
      return c;
    case kCC:
      return !c;
    case kMI:
      return n;
    case kPL:
      return !n;
    case kVS:
      return v;
    case kVC:
      return !v;
    case kHI:
      return c && !z;
    case kLS:
      return !c || z;
    case kGE:
      return n == v;
    case kLT:
      return n != v;
    case kGT:
      return !z && (n == v);
    case kLE:
      return z || (n != v);
    case kAL:
      return true;
    case kNV:
      return false;
  }
  return false;
}

ARM7TDMI::AddResult ARM7TDMI::addWithCarry(uint32_t lhs, uint32_t rhs,
                                           bool carryIn) {
  const uint64_t wide = static_cast<uint64_t>(lhs) +
                        static_cast<uint64_t>(rhs) +
                        static_cast<uint64_t>(carryIn);
  const uint32_t result = static_cast<uint32_t>(wide);
  const bool carry = (wide >> 32) != 0;
  const bool overflow =
      ((~(lhs ^ rhs) & (lhs ^ result)) & 0x80000000u) != 0;
  return {result, carry, overflow};
}

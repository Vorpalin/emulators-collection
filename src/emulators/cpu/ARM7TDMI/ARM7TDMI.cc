#include "emulators/cpu/ARM7TDMI/ARM7TDMI.hh"

#include <stdexcept>

ARM7TDMI::ARM7TDMI() { reset(); }

void ARM7TDMI::reset() {
  registers_.fill(0);
  cpsr_ = static_cast<uint32_t>(Mode::kSupervisor);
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
    case kEQ: return z;
    case kNE: return !z;
    case kCS: return c;
    case kCC: return !c;
    case kMI: return n;
    case kPL: return !n;
    case kVS: return v;
    case kVC: return !v;
    case kHI: return c && !z;
    case kLS: return !c || z;
    case kGE: return n == v;
    case kLT: return n != v;
    case kGT: return !z && (n == v);
    case kLE: return z || (n != v);
    case kAL: return true;
    case kNV: return false;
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

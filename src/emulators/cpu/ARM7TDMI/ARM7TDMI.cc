#include "emulators/cpu/ARM7TDMI/ARM7TDMI.hh"

#include <algorithm>
#include <bit>
#include <stdexcept>

ARM7TDMI::ARM7TDMI() { reset(); }

void ARM7TDMI::setMemoryCallbacks(Read8 read8, Read32 read32,
                                  Write8 write8, Write32 write32) {
  if (!read8 || !read32 || !write8 || !write32) {
    throw std::invalid_argument("ARM7TDMI memory callbacks must all be set");
  }
  read8_ = std::move(read8);
  read32_ = std::move(read32);
  write8_ = std::move(write8);
  write32_ = std::move(write32);
}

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


void ARM7TDMI::executeArmInstruction(uint32_t instruction) {
  if (thumbState()) {
    throw std::logic_error(
        "ARM7TDMI cannot execute an ARM instruction in Thumb state");
  }

  const uint32_t instructionAddress = registers_[kPc];
  const uint32_t sequentialPc = instructionAddress + 4u;
  const uint32_t pipelinePc = instructionAddress + 8u;
  const auto readRegister = [this, pipelinePc](uint32_t index) {
    return index == kPc ? pipelinePc : registers_[index];
  };

  const auto condition =
      static_cast<Condition>((instruction >> 28u) & 0xFu);
  if (!conditionPassed(condition)) {
    registers_[kPc] = sequentialPc;
    return;
  }

  // MUL and MLA use the ARMv4T 32-bit multiply datapath. The product is
  // truncated to 32 bits; these instructions do not modify C or V.
  if ((instruction & 0x0FC000F0u) == 0x00000090u) {
    const bool accumulate = (instruction & (1u << 21u)) != 0;
    const bool setFlags = (instruction & (1u << 20u)) != 0;
    const uint32_t rd = (instruction >> 16u) & 0xFu;
    const uint32_t rn = (instruction >> 12u) & 0xFu;
    const uint32_t rs = (instruction >> 8u) & 0xFu;
    const uint32_t rm = instruction & 0xFu;
    if (rd == kPc || rs == kPc || rm == kPc ||
        (accumulate && rn == kPc) || rd == rm) {
      throw std::invalid_argument(
          "ARM7TDMI multiply instruction uses an unpredictable register encoding");
    }
    const uint64_t product =
        static_cast<uint64_t>(registers_[rm]) * registers_[rs];
    uint32_t result = static_cast<uint32_t>(product);
    if (accumulate) result += registers_[rn];
    registers_[kPc] = sequentialPc;
    registers_[rd] = result;
    if (setFlags) setNz(result);
    return;
  }

  // Single data transfer: LDR/STR and LDRB/STRB (immediate or shifted
  // register offset, pre/post indexing, optional writeback).
  if (((instruction >> 26u) & 0x3u) == 0x1u) {
    if (!read8_ || !read32_ || !write8_ || !write32_) {
      throw std::logic_error("ARM7TDMI load/store requires memory callbacks");
    }
    const bool registerOffset = (instruction & (1u << 25u)) != 0;
    const bool preIndex = (instruction & (1u << 24u)) != 0;
    const bool addOffset = (instruction & (1u << 23u)) != 0;
    const bool byteTransfer = (instruction & (1u << 22u)) != 0;
    const bool writeBack = (instruction & (1u << 21u)) != 0;
    const bool load = (instruction & (1u << 20u)) != 0;
    const uint32_t rn = (instruction >> 16u) & 0xFu;
    const uint32_t rd = (instruction >> 12u) & 0xFu;
    if (registerOffset && (instruction & (1u << 4u)) != 0) {
      throw std::invalid_argument("ARM7TDMI load/store register shift encoding is invalid");
    }
    if (writeBack && rn == kPc) {
      throw std::invalid_argument("ARM7TDMI load/store cannot write back PC");
    }
    if (writeBack && load && rn == rd) {
      throw std::invalid_argument("ARM7TDMI load with base/destination overlap is unpredictable");
    }
    const uint32_t base = readRegister(rn);
    uint32_t offset = instruction & 0xFFFu;
    if (registerOffset) {
      const uint32_t rm = instruction & 0xFu;
      const uint32_t shift = (instruction >> 7u) & 0x1Fu;
      offset = shift == 0 ? readRegister(rm) : readRegister(rm) << shift;
    }
    const uint32_t adjusted = addOffset ? base + offset : base - offset;
    const uint32_t address = preIndex ? adjusted : base;
    if (load) {
      const uint32_t value = byteTransfer
          ? static_cast<uint32_t>(read8_(address))
          : std::rotr(read32_(address & ~3u), static_cast<int>((address & 3u) * 8u));
      if (rd == kPc) {
        registers_[kPc] = value & (thumbState() ? ~1u : ~3u);
        if (writeBack || !preIndex) registers_[rn] = adjusted;
        return;
      }
      registers_[rd] = value;
    } else if (byteTransfer) {
      write8_(address, static_cast<uint8_t>(readRegister(rd) & 0xFFu));
    } else {
      write32_(address & ~3u, readRegister(rd));
    }
    if (writeBack || !preIndex) registers_[rn] = adjusted;
    registers_[kPc] = sequentialPc;
    return;
  }

  // B and BL use a signed, word-aligned displacement relative to the
  // ARM pipeline PC (current instruction address + 8).
  if (((instruction >> 25u) & 0x7u) == 0x5u) {
    uint32_t displacement = (instruction & 0x00FFFFFFu) << 2u;
    if ((displacement & 0x02000000u) != 0) {
      displacement |= 0xFC000000u;
    }
    if ((instruction & (1u << 24u)) != 0) {
      registers_[kLr] = sequentialPc;
    }
    registers_[kPc] = pipelinePc + displacement;
    return;
  }

  if (((instruction >> 26u) & 0x3u) != 0) {
    throw std::invalid_argument(
        "ARM7TDMI instruction is not a data-processing instruction");
  }

  const bool immediateOperand = (instruction & (1u << 25u)) != 0;
  const uint32_t opcode = (instruction >> 21u) & 0xFu;
  const bool setFlags = (instruction & (1u << 20u)) != 0;
  const uint32_t rn = (instruction >> 16u) & 0xFu;
  const uint32_t rd = (instruction >> 12u) & 0xFu;
  const uint32_t lhs = readRegister(rn);

  struct ShiftResult {
    uint32_t value;
    bool carry;
  };

  ShiftResult shifted{};
  if (immediateOperand) {
    const uint32_t immediate = instruction & 0xFFu;
    const uint32_t rotate = ((instruction >> 8u) & 0xFu) * 2u;
    shifted.value = std::rotr(immediate, static_cast<int>(rotate));
    shifted.carry = rotate == 0 ? flagC()
                                : (shifted.value & kFlagN) != 0;
  } else {
    const uint32_t rm = instruction & 0xFu;
    const uint32_t value = readRegister(rm);
    const uint32_t shiftType = (instruction >> 5u) & 0x3u;
    const bool registerShift = (instruction & (1u << 4u)) != 0;
    uint32_t amount = (instruction >> 7u) & 0x1Fu;

    if (registerShift) {
      if ((instruction & (1u << 7u)) != 0) {
        throw std::invalid_argument(
            "ARM7TDMI register-shift encoding has bit 7 set");
      }
      const uint32_t rs = (instruction >> 8u) & 0xFu;
      amount = readRegister(rs) & 0xFFu;
      if (amount == 0) {
        shifted = {value, flagC()};
      } else {
        switch (shiftType) {
          case 0:  // LSL
            if (amount < 32u) {
              shifted = {value << amount,
                         ((value >> (32u - amount)) & 1u) != 0};
            } else if (amount == 32u) {
              shifted = {0, (value & 1u) != 0};
            } else {
              shifted = {0, false};
            }
            break;
          case 1:  // LSR
            if (amount < 32u) {
              shifted = {value >> amount,
                         ((value >> (amount - 1u)) & 1u) != 0};
            } else if (amount == 32u) {
              shifted = {0, (value & kFlagN) != 0};
            } else {
              shifted = {0, false};
            }
            break;
          case 2:  // ASR
            if (amount < 32u) {
              const bool sign = (value & kFlagN) != 0;
              const uint32_t fill =
                  sign ? (~uint32_t{0} << (32u - amount)) : 0u;
              shifted = {(value >> amount) | fill,
                         ((value >> (amount - 1u)) & 1u) != 0};
            } else {
              const bool sign = (value & kFlagN) != 0;
              shifted = {sign ? ~uint32_t{0} : 0u, sign};
            }
            break;
          case 3:  // ROR
            shifted.value = std::rotr(value, static_cast<int>(amount & 31u));
            shifted.carry = (shifted.value & kFlagN) != 0;
            break;
        }
      }
    } else {
      switch (shiftType) {
        case 0:  // LSL
          if (amount == 0) {
            shifted = {value, flagC()};
          } else {
            shifted = {value << amount,
                       ((value >> (32u - amount)) & 1u) != 0};
          }
          break;
        case 1:  // LSR #0 encodes LSR #32
          if (amount == 0) amount = 32u;
          shifted = {amount == 32u ? 0u : value >> amount,
                     ((value >> (amount - 1u)) & 1u) != 0};
          break;
        case 2:  // ASR #0 encodes ASR #32
          if (amount == 0) amount = 32u;
          if (amount == 32u) {
            const bool sign = (value & kFlagN) != 0;
            shifted = {sign ? ~uint32_t{0} : 0u, sign};
          } else {
            const bool sign = (value & kFlagN) != 0;
            const uint32_t fill =
                sign ? (~uint32_t{0} << (32u - amount)) : 0u;
            shifted = {(value >> amount) | fill,
                       ((value >> (amount - 1u)) & 1u) != 0};
          }
          break;
        case 3:  // ROR #0 encodes RRX
          if (amount == 0) {
            shifted = {(flagC() ? kFlagN : 0u) | (value >> 1u),
                       (value & 1u) != 0};
          } else {
            shifted.value = std::rotr(value, static_cast<int>(amount));
            shifted.carry = (shifted.value & kFlagN) != 0;
          }
          break;
      }
    }
  }

  const uint32_t rhs = shifted.value;
  AddResult arithmetic{0, false, false};
  uint32_t result = 0;
  bool arithmeticOperation = false;
  bool writesResult = true;
  bool updatesFlags = setFlags;

  switch (opcode) {
    case 0x0:  // AND
      result = lhs & rhs;
      break;
    case 0x1:  // EOR
      result = lhs ^ rhs;
      break;
    case 0x2:  // SUB
      arithmetic = addWithCarry(lhs, ~rhs, true);
      arithmeticOperation = true;
      result = arithmetic.value;
      break;
    case 0x3:  // RSB
      arithmetic = addWithCarry(rhs, ~lhs, true);
      arithmeticOperation = true;
      result = arithmetic.value;
      break;
    case 0x4:  // ADD
      arithmetic = addWithCarry(lhs, rhs, false);
      arithmeticOperation = true;
      result = arithmetic.value;
      break;
    case 0x5:  // ADC
      arithmetic = addWithCarry(lhs, rhs, flagC());
      arithmeticOperation = true;
      result = arithmetic.value;
      break;
    case 0x6:  // SBC
      arithmetic = addWithCarry(lhs, ~rhs, flagC());
      arithmeticOperation = true;
      result = arithmetic.value;
      break;
    case 0x7:  // RSC
      arithmetic = addWithCarry(rhs, ~lhs, flagC());
      arithmeticOperation = true;
      result = arithmetic.value;
      break;
    case 0x8:  // TST
      result = lhs & rhs;
      writesResult = false;
      updatesFlags = true;
      break;
    case 0x9:  // TEQ
      result = lhs ^ rhs;
      writesResult = false;
      updatesFlags = true;
      break;
    case 0xA:  // CMP
      arithmetic = addWithCarry(lhs, ~rhs, true);
      arithmeticOperation = true;
      result = arithmetic.value;
      writesResult = false;
      updatesFlags = true;
      break;
    case 0xB:  // CMN
      arithmetic = addWithCarry(lhs, rhs, false);
      arithmeticOperation = true;
      result = arithmetic.value;
      writesResult = false;
      updatesFlags = true;
      break;
    case 0xC:  // ORR
      result = lhs | rhs;
      break;
    case 0xD:  // MOV
      result = rhs;
      break;
    case 0xE:  // BIC
      result = lhs & ~rhs;
      break;
    case 0xF:  // MVN
      result = ~rhs;
      break;
  }

  const bool testOperation = opcode >= 0x8u && opcode <= 0xBu;
  if (testOperation && !setFlags) {
    throw std::invalid_argument(
        "ARM7TDMI test/compare instructions must set flags");
  }

  if (writesResult && rd == kPc && setFlags && !hasSpsr()) {
    throw std::logic_error(
        "ARM7TDMI flag-setting PC write requires a privileged SPSR");
  }

  registers_[kPc] = sequentialPc;
  if (writesResult) {
    if (rd == kPc) {
      if (setFlags) {
        const uint32_t savedStatus = spsr();
        setCpsr(savedStatus);
      }
      const uint32_t alignmentMask = thumbState() ? ~1u : ~3u;
      registers_[kPc] = result & alignmentMask;
      return;
    }
    registers_[rd] = result;
  }

  if (updatesFlags) {
    setNz(result);
    if (arithmeticOperation) {
      setCarry(arithmetic.carry);
      setOverflow(arithmetic.overflow);
    } else {
      setCarry(shifted.carry);
    }
  }
}

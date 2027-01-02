#include "emulators/cpu/ARM7TDMI/ARM7TDMI.hh"

#include <algorithm>
#include <bit>
#include <stdexcept>
#include <utility>

namespace {
// Word and halfword accesses are aligned on the bus, except to cartridge RAM:
// its 8-bit bus uses the low address bits to select the byte.
constexpr uint32_t busAddress(uint32_t address, uint32_t alignment) {
  return (address >> 25u) == 7u ? address : address & ~(alignment - 1u);
}

unsigned multiplyInternalCycles(uint32_t value, bool accumulate,
                               bool longMultiply = false,
                               bool signedMultiplier = true) {
  unsigned cycles = 4;
  const auto upperBitsAreZero = [value](uint32_t mask) {
    return (value & mask) == 0u;
  };
  const auto upperBitsAreOnes = [value](uint32_t mask) {
    return (value & mask) == mask;
  };
  if (upperBitsAreZero(0xFFFFFF00u) ||
      (signedMultiplier && upperBitsAreOnes(0xFFFFFF00u))) {
    cycles = 1;
  } else if (upperBitsAreZero(0xFFFF0000u) ||
             (signedMultiplier && upperBitsAreOnes(0xFFFF0000u))) {
    cycles = 2;
  } else if (upperBitsAreZero(0xFF000000u) ||
             (signedMultiplier && upperBitsAreOnes(0xFF000000u))) {
    cycles = 3;
  }
  // MUL/MLA use m/(m+1) internal cycles. Long multiply adds one extra
  // cycle for the 64-bit result path; long accumulate adds another.
  return cycles + (longMultiply ? 1u : 0u) +
         (accumulate ? 1u : 0u);
}
}  // namespace

ARM7TDMI::ARM7TDMI() { reset(); }

void ARM7TDMI::setMemoryCallbacks(Read8 read8, Read32 read32, Write8 write8,
                                  Write32 write32, Read16 read16,
                                  Write16 write16) {
  if (!read8 || !read32 || !write8 || !write32) {
    throw std::invalid_argument("ARM7TDMI memory callbacks must all be set");
  }
  read8_ = std::move(read8);
  read16_ = read16 ? std::move(read16) : Read16([this](uint32_t a) {
    return static_cast<uint16_t>(read8_(a) | (uint16_t{read8_(a + 1u)} << 8u));
  });
  read32_ = std::move(read32);
  write8_ = std::move(write8);
  write16_ =
      write16 ? std::move(write16) : Write16([this](uint32_t a, uint16_t v) {
        write8_(a, static_cast<uint8_t>(v));
        write8_(a + 1u, static_cast<uint8_t>(v >> 8u));
      });
  write32_ = std::move(write32);
}

ARM7TDMI::State ARM7TDMI::state() const {
  return {registers_, userR8R14_, fiqR8R14_, exceptionBanks_, cpsr_};
}

bool ARM7TDMI::restoreState(const State& state) {
  const Mode restoredMode = static_cast<Mode>(state.cpsr & kModeMask);
  if (!isValidMode(restoredMode)) return false;
  registers_ = state.registers;
  userR8R14_ = state.userR8R14;
  fiqR8R14_ = state.fiqR8R14;
  exceptionBanks_ = state.exceptionBanks;
  cpsr_ = state.cpsr;
  registers_[kPc] &= thumbState() ? ~1u : ~3u;
  return true;
}

void ARM7TDMI::reset() {
  registers_.fill(0);
  userR8R14_.fill(0);
  fiqR8R14_.fill(0);
  exceptionBanks_.fill({});
  irqLine_ = false;
  fiqLine_ = false;
  pendingAbortWritebackValid_ = false;
  pendingAbortWritebackRegister_ = 0;
  pendingAbortWritebackValue_ = 0;
  lastAbortInfo_ = {};
  lastStepCycles_ = 1;
  lastStepFlushedPipeline_ = false;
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

  std::copy(userR8R14_.begin(), userR8R14_.begin() + 5, registers_.begin() + 8);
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
    throw std::invalid_argument(
        "ARM7TDMI exception target must be a valid privileged mode");
  }

  exceptionBanks_[exceptionBankIndex(targetMode)].spsr = cpsr_;

  uint32_t exceptionCpsr = (cpsr_ & ~(kModeMask | kFlagT)) |
                           static_cast<uint32_t>(targetMode) | kFlagI;
  if (targetMode == Mode::kFiq) {
    exceptionCpsr |= kFlagF;
  }

  setCpsr(exceptionCpsr);
  registers_[kLr] = returnAddress;
  registers_[kPc] = vectorAddress;
}

void ARM7TDMI::enterDataAbort(uint32_t faultInstructionAddress) {
  // ARM7TDMI data-abort return sequence is SUBS pc, lr, #8.
  lastStepFlushedPipeline_ = true;
  enterException(Mode::kAbort, 0x10u, faultInstructionAddress + 8u);
  lastStepCycles_ = 3u;
  if (internalCycleCallback_) internalCycleCallback_(lastStepCycles_);
}

void ARM7TDMI::enterPrefetchAbort(uint32_t faultInstructionAddress) {
  // ARM7TDMI prefetch-abort return sequence is SUBS pc, lr, #4.
  lastStepFlushedPipeline_ = true;
  enterException(Mode::kAbort, 0x0Cu, faultInstructionAddress + 4u);
  lastStepCycles_ = 3u;
  if (internalCycleCallback_) internalCycleCallback_(lastStepCycles_);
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
  lastStepFlushedPipeline_ = true;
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
  const bool overflow = ((~(lhs ^ rhs) & (lhs ^ result)) & 0x80000000u) != 0;
  return {result, carry, overflow};
}

void ARM7TDMI::step() {
  lastStepFlushedPipeline_ = false;
  pendingAbortWritebackValid_ = false;
  const bool thumb = thumbState();
  const uint32_t instructionAddress = registers_[kPc];
  lastStepCycles_ =
      1;  // Internal execute cycle; bus fetch/data waits are external.
  const uint32_t exceptionReturnAddress =
      instructionAddress + (thumb ? 4u : 8u);
  if (fiqLine_ && (cpsr_ & kFlagF) == 0) {
    lastStepFlushedPipeline_ = true;
    enterException(Mode::kFiq, 0x1Cu, exceptionReturnAddress);
    lastStepCycles_ = 3u;
    if (internalCycleCallback_) internalCycleCallback_(lastStepCycles_);
    return;
  }
  if (irqLine_ && (cpsr_ & kFlagI) == 0) {
    lastStepFlushedPipeline_ = true;
    enterException(Mode::kIrq, 0x18u, exceptionReturnAddress);
    lastStepCycles_ = 3u;
    if (internalCycleCallback_) internalCycleCallback_(lastStepCycles_);
    return;
  }
  try {
    if (thumb) {
      if (!read16_)
        throw std::logic_error(
            "Thumb instruction fetch requires memory callbacks");
      const uint16_t opcode = read16_(instructionAddress & ~1u);
      if (internalCycleCallback_) internalCycleCallback_(1u);
      executeThumbInstruction(opcode);
    } else {
      if (!read32_)
        throw std::logic_error("ARM instruction fetch requires memory callbacks");
      const uint32_t opcode = read32_(instructionAddress & ~3u);
      if (internalCycleCallback_) internalCycleCallback_(1u);
      executeArmInstruction(opcode);
    }
    pendingAbortWritebackValid_ = false;
  } catch (const MemoryAccessFault& fault) {
    lastAbortInfo_ = {fault.address(), fault.instructionFetch(),
                      fault.writeAccess(), true};
    if (!fault.instructionFetch() && pendingAbortWritebackValid_)
      registers_[pendingAbortWritebackRegister_] = pendingAbortWritebackValue_;
    pendingAbortWritebackValid_ = false;
    lastStepFlushedPipeline_ = true;
    if (fault.instructionFetch())
      enterPrefetchAbort(instructionAddress);
    else
      enterDataAbort(instructionAddress);
    lastStepCycles_ = 3u;
    // A data abort follows a successful instruction fetch (already charged
    // above); only the two remaining internal exception-entry cycles accrue
    // here. A prefetch abort has no successful fetch cycle to subtract.
    if (internalCycleCallback_)
      internalCycleCallback_(fault.instructionFetch() ? 3u : 2u);
  }
  if (lastStepFlushedPipeline_ && lastStepCycles_ == 1u) {
    lastStepCycles_ += 2u;
    if (internalCycleCallback_) internalCycleCallback_(2u);
  }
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
  const auto undefinedInstruction = [this, sequentialPc]() {
    lastStepFlushedPipeline_ = true;
    enterException(Mode::kUndefined, 0x04u, sequentialPc);
  };

  const auto condition = static_cast<Condition>((instruction >> 28u) & 0xFu);
  if (condition == kNV) {
    lastStepFlushedPipeline_ = true;
    enterException(Mode::kUndefined, 0x04u, sequentialPc);
    return;
  }
  if (!conditionPassed(condition)) {
    registers_[kPc] = sequentialPc;
    return;
  }

  // SWP/SWPB perform an atomic read followed by a write at one address.
  if ((instruction & 0x0FB00FF0u) == 0x01000090u) {
    if (!read8_ || !read32_ || !write8_ || !write32_)
      throw std::logic_error("SWP requires memory callbacks");
    const bool byte = (instruction & (1u << 22u)) != 0;
    const uint32_t rn = (instruction >> 16u) & 15u,
                   rd = (instruction >> 12u) & 15u, rm = instruction & 15u;
    if (rn == kPc || rd == kPc || rm == kPc) {
      undefinedInstruction();
      return;
    }
    const uint32_t address = registers_[rn], source = registers_[rm];
    const uint32_t old = byte
                             ? read8_(address)
                             : std::rotr(read32_(busAddress(address, 4u)),
                                         static_cast<int>((address & 3u) * 8u));
    if (byte)
      write8_(address, static_cast<uint8_t>(source));
    else
      write32_(busAddress(address, 4u), source);
    registers_[rd] = old;
    registers_[kPc] = sequentialPc;
    return;
  }

  // Signed/unsigned long multiply and accumulate (UMULL/UMLAL/SMULL/SMLAL).
  if ((instruction & 0x0F8000F0u) == 0x00800090u) {
    const bool signedMultiply = (instruction & (1u << 22u)) != 0;
    const bool accumulate = (instruction & (1u << 21u)) != 0;
    const bool setFlags = (instruction & (1u << 20u)) != 0;
    const uint32_t rdHi = (instruction >> 16u) & 15u,
                   rdLo = (instruction >> 12u) & 15u;
    const uint32_t rs = (instruction >> 8u) & 15u, rm = instruction & 15u;
    if (rdHi == kPc || rdLo == kPc || rs == kPc || rm == kPc ||
        rdHi == rdLo || rdHi == rm || rdLo == rm) {
      undefinedInstruction();
      return;
    }
    const unsigned multiplyCycles =
        multiplyInternalCycles(registers_[rs], accumulate, true, signedMultiply);
    if (multiplyCycles > lastStepCycles_ && internalCycleCallback_)
      internalCycleCallback_(multiplyCycles - lastStepCycles_);
    lastStepCycles_ = multiplyCycles;
    uint64_t product = 0;
    if (signedMultiply)
      product = static_cast<uint64_t>(
          static_cast<int64_t>(static_cast<int32_t>(registers_[rm])) *
          static_cast<int64_t>(static_cast<int32_t>(registers_[rs])));
    else
      product = static_cast<uint64_t>(registers_[rm]) * registers_[rs];
    if (accumulate)
      product +=
          (static_cast<uint64_t>(registers_[rdHi]) << 32u) | registers_[rdLo];
    registers_[rdLo] = static_cast<uint32_t>(product);
    registers_[rdHi] = static_cast<uint32_t>(product >> 32u);
    if (setFlags) {
      cpsr_ &= ~(kFlagN | kFlagZ);
      if (product == 0) cpsr_ |= kFlagZ;
      if ((product >> 63u) != 0) cpsr_ |= kFlagN;
    }
    registers_[kPc] = sequentialPc;
    return;
  }

  // Software interrupt enters Supervisor mode using the ARM SWI vector.
  if ((instruction & 0x0F000000u) == 0x0F000000u) {
    registers_[kPc] = sequentialPc;
    if (softwareInterrupt_ && softwareInterrupt_((instruction >> 16u) & 0xFFu))
      return;
    lastStepFlushedPipeline_ = true;
    enterException(Mode::kSupervisor, 0x08u, sequentialPc);
    return;
  }

  // BX switches instruction set according to bit 0 of the target.
  if ((instruction & 0x0FFFFFF0u) == 0x012FFF10u) {
    lastStepFlushedPipeline_ = true;
    const uint32_t target = readRegister(instruction & 15u);
    const bool thumb = (target & 1u) != 0;
    cpsr_ = thumb ? (cpsr_ | kFlagT) : (cpsr_ & ~kFlagT);
    registers_[kPc] = target & (thumb ? ~1u : ~3u);
    return;
  }

  // MRS transfers CPSR/SPSR to a general-purpose register.
  if ((instruction & 0x0FBF0FFFu) == 0x010F0000u) {
    const bool saved = (instruction & (1u << 22u)) != 0;
    const uint32_t rd = (instruction >> 12u) & 15u;
    if (rd == kPc || (saved && !hasSpsr())) {
      lastStepFlushedPipeline_ = true;
      enterException(Mode::kUndefined, 0x04u, sequentialPc);
      return;
    }
    registers_[kPc] = sequentialPc;
    registers_[rd] = saved ? spsr() : cpsr_;
    return;
  }

  // MSR register/immediate forms. User mode may only update NZCVQ flags;
  // privileged modes may additionally update control/extension/status fields.
  if ((instruction & 0x0DB0F000u) == 0x0120F000u) {
    const bool saved = (instruction & (1u << 22u)) != 0;
    const uint32_t fieldMask = (instruction >> 16u) & 15u;
    uint32_t operand = 0;
    if ((instruction & (1u << 25u)) != 0) {
      const uint32_t imm = instruction & 0xFFu;
      operand =
          std::rotr(imm, static_cast<int>(((instruction >> 8u) & 15u) * 2u));
    } else {
      operand = readRegister(instruction & 15u);
    }
    uint32_t mask = 0;
    if (fieldMask & 1u) mask |= 0x000000FFu;
    if (fieldMask & 2u) mask |= 0x0000FF00u;
    if (fieldMask & 4u) mask |= 0x00FF0000u;
    if (fieldMask & 8u) mask |= 0xFF000000u;
    if (saved) {
      if (!hasSpsr()) {
        lastStepFlushedPipeline_ = true;
        enterException(Mode::kUndefined, 0x04u, sequentialPc);
        return;
      }
      setSpsr((spsr() & ~mask) | (operand & mask));
    } else {
      if (mode() == Mode::kUser) mask &= 0xF0000000u;
      // ARM7TDMI does not permit software to change CPSR.T with MSR.
      // The TRM defines a forced T-bit change as Unpredictable; trap it
      // deterministically rather than silently switching execution state.
      if ((mask & kFlagT) != 0u &&
          ((operand ^ cpsr_) & kFlagT) != 0u) {
        undefinedInstruction();
        return;
      }
      setCpsr((cpsr_ & ~mask) | (operand & mask));
    }
    registers_[kPc] = sequentialPc;
    return;
  }

  // Block data transfer (LDM/STM), including all four addressing modes.
  if (((instruction >> 25u) & 7u) == 4u) {
    if (!read32_ || !write32_)
      throw std::logic_error("LDM/STM requires memory callbacks");
    const bool pre = (instruction & (1u << 24u)) != 0,
               up = (instruction & (1u << 23u)) != 0;
    const bool user = (instruction & (1u << 22u)) != 0,
               writeBack = (instruction & (1u << 21u)) != 0;
    const bool load = (instruction & (1u << 20u)) != 0;
    const uint32_t rn = (instruction >> 16u) & 15u,
                   encodedList = instruction & 0xFFFFu;
    // An empty list transfers PC and moves the base by 16 words.
    const uint32_t list = encodedList == 0 ? 1u << kPc : encodedList;
    if (writeBack && rn == kPc) {
      undefinedInstruction();
      return;
    }
    const uint32_t count = encodedList == 0 ? 16u : std::popcount(list),
                   base = readRegister(rn);
    const uint32_t finalBase = up ? base + 4u * count : base - 4u * count;
    if (writeBack || (load && (list & (1u << rn)) != 0u)) {
      // The base-updated abort model restores the final modified base after
      // an aborted LDM even when Rn itself was loaded from the register list.
      pendingAbortWritebackValid_ = true;
      pendingAbortWritebackRegister_ = rn;
      pendingAbortWritebackValue_ = finalBase;
    }
    uint32_t address =
        up ? base + (pre ? 4u : 0u) : base - 4u * count + (pre ? 0u : 4u);
    const bool restoreStatus = load && user && (list & (1u << kPc)) != 0;
    const auto readUserRegister = [this, &readRegister](uint32_t index) {
      if (index < 8u || index == kPc) return readRegister(index);
      if (mode() == Mode::kFiq) return userR8R14_[index - 8u];
      if (index < 13u || mode() == Mode::kUser || mode() == Mode::kSystem)
        return registers_[index];
      return userR8R14_[index - 8u];
    };
    const auto writeUserRegister = [this](uint32_t index, uint32_t value) {
      if (index < 8u || index == kPc) {
        registers_[index] = value;
      } else if (mode() == Mode::kFiq ||
                 (index >= 13u && mode() != Mode::kUser &&
                  mode() != Mode::kSystem)) {
        userR8R14_[index - 8u] = value;
      } else {
        registers_[index] = value;
      }
    };
    std::exception_ptr dataAbort;
    for (uint32_t regIndex = 0; regIndex < 16; ++regIndex) {
      if ((list & (1u << regIndex)) == 0) continue;
      if (load) {
        uint32_t value = 0;
        try {
          value = read32_(address & ~3u);
        } catch (const MemoryAccessFault&) {
          if (!dataAbort) dataAbort = std::current_exception();
        }
        // ARM7TDMI completes the block transfer, but suppresses all register
        // writes after the first abort has been signaled.
        if (!dataAbort) {
          if (regIndex == kPc) {
            lastStepFlushedPipeline_ = true;
            if (restoreStatus && hasSpsr()) setCpsr(spsr());
            registers_[kPc] = value & (thumbState() ? ~1u : ~3u);
          } else if (user && !restoreStatus) {
            writeUserRegister(regIndex, value);
          } else {
            registers_[regIndex] = value;
          }
        }
      } else {
        uint32_t value =
            user ? readUserRegister(regIndex) : readRegister(regIndex);
        if (regIndex == rn && writeBack) {
          const uint32_t lowerMask =
              regIndex == 0 ? 0u : ((1u << regIndex) - 1u);
          if ((list & lowerMask) != 0) value = finalBase;
        }
        try {
          write32_(address & ~3u, value);
        } catch (const MemoryAccessFault&) {
          if (!dataAbort) dataAbort = std::current_exception();
        }
      }
      address += 4u;
    }
    if (dataAbort) std::rethrow_exception(dataAbort);
    if (writeBack && !(load && (list & (1u << rn)) != 0))
      registers_[rn] = finalBase;
    pendingAbortWritebackValid_ = false;
    if (!(load && (list & (1u << kPc)))) registers_[kPc] = sequentialPc;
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
    if (rd == kPc || rs == kPc || rm == kPc || rd == rm ||
        (accumulate && rn == kPc)) {
      undefinedInstruction();
      return;
    }
    const unsigned multiplyCycles =
        multiplyInternalCycles(registers_[rs], accumulate);
    if (multiplyCycles > lastStepCycles_ && internalCycleCallback_)
      internalCycleCallback_(multiplyCycles - lastStepCycles_);
    lastStepCycles_ = multiplyCycles;
    const uint64_t product =
        static_cast<uint64_t>(registers_[rm]) * registers_[rs];
    uint32_t result = static_cast<uint32_t>(product);
    if (accumulate) result += registers_[rn];
    registers_[kPc] = sequentialPc;
    registers_[rd] = result;
    if (setFlags) setNz(result);
    return;
  }

  // Halfword and signed transfers (LDRH/STRH/LDRSB/LDRSH).
  if ((instruction & 0x0E000090u) == 0x00000090u &&
      ((instruction >> 5u) & 0x3u) != 0u) {
    if (!read8_ || !write8_)
      throw std::logic_error(
          "ARM7TDMI halfword transfer requires memory callbacks");
    const bool pre = (instruction & (1u << 24u)) != 0,
               up = (instruction & (1u << 23u)) != 0;
    const bool immediate = (instruction & (1u << 22u)) != 0,
               writeBack = (instruction & (1u << 21u)) != 0;
    const bool load = (instruction & (1u << 20u)) != 0;
    const uint32_t rn = (instruction >> 16u) & 15u,
                   rd = (instruction >> 12u) & 15u;
    const uint32_t sh = (instruction >> 5u) & 3u;
    const uint32_t rm = instruction & 15u;
    if ((!load && sh != 1u) ||
        ((!pre || writeBack) && rn == kPc) ||
        (load && rd == kPc) || (!immediate && rm == kPc)) {
      undefinedInstruction();
      return;
    }
    const uint32_t base = readRegister(rn);
    const uint32_t offset =
        immediate ? (((instruction >> 8u) & 15u) << 4u) | (instruction & 15u)
                  : readRegister(instruction & 15u);
    const uint32_t adjusted = up ? base + offset : base - offset,
                   address = pre ? adjusted : base;
    const bool applyWriteBack =
        (writeBack || !pre) && !(load && rn == rd);
    if (applyWriteBack) {
      pendingAbortWritebackValid_ = true;
      pendingAbortWritebackRegister_ = rn;
      pendingAbortWritebackValue_ = adjusted;
    }
    uint32_t value = 0;
    if ((sh == 1u || sh == 3u || !load) && (address & 1u) != 0u) {
      // ARM7TDMI defines odd-address halfword transfers as Unpredictable.
      // Trap deterministically rather than inventing a byte rotation.
      undefinedInstruction();
      return;
    }
    if (load) {
      if (sh == 1u) {
        value = read16_(address);
      } else if (sh == 2u) {
        value = static_cast<uint32_t>(
            static_cast<int32_t>(static_cast<int8_t>(read8_(address))));
      } else {
        const uint32_t half = read16_(address);
        value = static_cast<uint32_t>(
            static_cast<int32_t>(static_cast<int16_t>(half)));
      }
      if (rd == kPc) {
        lastStepFlushedPipeline_ = true;
        registers_[kPc] = value & ~3u;
        if (applyWriteBack) registers_[rn] = adjusted;
        pendingAbortWritebackValid_ = false;
        return;
      }
      registers_[rd] = value;
    } else {
      const uint32_t source = readRegister(rd) + (rd == kPc ? 4u : 0u);
      write16_(busAddress(address, 2u), static_cast<uint16_t>(source));
    }
    if (applyWriteBack) registers_[rn] = adjusted;
    pendingAbortWritebackValid_ = false;
    registers_[kPc] = sequentialPc;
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
    if ((registerOffset && ((instruction & (1u << 4u)) != 0 ||
                            (instruction & 15u) == kPc)) ||
        ((!preIndex || writeBack) && rn == kPc) ||
        (byteTransfer && rd == kPc)) {
      undefinedInstruction();
      return;
    }
    const uint32_t base = readRegister(rn);
    uint32_t offset = instruction & 0xFFFu;
    if (registerOffset) {
      const uint32_t rm = instruction & 0xFu;
      const uint32_t shift = (instruction >> 7u) & 0x1Fu;
      const uint32_t value = readRegister(rm);
      switch ((instruction >> 5u) & 3u) {
        case 0:  // LSL
          offset = value << shift;
          break;
        case 1:  // LSR, #0 encodes #32
          offset = shift == 0 ? 0u : value >> shift;
          break;
        case 2: {  // ASR, #0 encodes #32
          const uint32_t amount = shift == 0 ? 31u : shift;
          const uint32_t fill =
              (value & kFlagN) != 0 && amount != 0 ? ~(~0u >> amount) : 0u;
          offset = (value >> amount) | fill;
          break;
        }
        default:  // ROR, #0 encodes RRX
          offset = shift == 0 ? (flagC() ? kFlagN : 0u) | (value >> 1u)
                              : std::rotr(value, static_cast<int>(shift));
          break;
      }
    }
    const uint32_t adjusted = addOffset ? base + offset : base - offset;
    const uint32_t address = preIndex ? adjusted : base;
    const bool applyWriteBack =
        (writeBack || !preIndex) && !(load && rn == rd);
    if (applyWriteBack) {
      pendingAbortWritebackValid_ = true;
      pendingAbortWritebackRegister_ = rn;
      pendingAbortWritebackValue_ = adjusted;
    }
    if (load) {
      const uint32_t value =
          byteTransfer ? static_cast<uint32_t>(read8_(address))
                       : std::rotr(read32_(busAddress(address, 4u)),
                                   static_cast<int>((address & 3u) * 8u));
      if (rd == kPc) {
        lastStepFlushedPipeline_ = true;
        registers_[kPc] = value & (thumbState() ? ~1u : ~3u);
        if (applyWriteBack) registers_[rn] = adjusted;
        pendingAbortWritebackValid_ = false;
        return;
      }
      registers_[rd] = value;
    } else if (byteTransfer) {
      write8_(address, static_cast<uint8_t>(readRegister(rd) & 0xFFu));
    } else {
      write32_(busAddress(address, 4u),
               readRegister(rd) + (rd == kPc ? 4u : 0u));
    }
    if (applyWriteBack) registers_[rn] = adjusted;
    pendingAbortWritebackValid_ = false;
    registers_[kPc] = sequentialPc;
    return;
  }

  // B and BL use a signed, word-aligned displacement relative to the
  // ARM pipeline PC (current instruction address + 8).
  if (((instruction >> 25u) & 0x7u) == 0x5u) {
    lastStepFlushedPipeline_ = true;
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
    lastStepFlushedPipeline_ = true;
    enterException(Mode::kUndefined, 0x04u, sequentialPc);
    return;
  }

  const bool immediateOperand = (instruction & (1u << 25u)) != 0;
  const uint32_t opcode = (instruction >> 21u) & 0xFu;
  const bool setFlags = (instruction & (1u << 20u)) != 0;
  const uint32_t rn = (instruction >> 16u) & 0xFu;
  const uint32_t rd = (instruction >> 12u) & 0xFu;
  const bool shiftByRegister =
      !immediateOperand && (instruction & (1u << 4u)) != 0;
  const auto readOperand = [&](uint32_t index) {
    return index == kPc && shiftByRegister ? pipelinePc + 4u
                                           : readRegister(index);
  };
  const uint32_t lhs = readOperand(rn);

  struct ShiftResult {
    uint32_t value;
    bool carry;
  };

  ShiftResult shifted{};
  if (immediateOperand) {
    const uint32_t immediate = instruction & 0xFFu;
    const uint32_t rotate = ((instruction >> 8u) & 0xFu) * 2u;
    shifted.value = std::rotr(immediate, static_cast<int>(rotate));
    shifted.carry = rotate == 0 ? flagC() : (shifted.value & kFlagN) != 0;
  } else {
    const uint32_t rm = instruction & 0xFu;
    const uint32_t value = readOperand(rm);
    const uint32_t shiftType = (instruction >> 5u) & 0x3u;
    const bool registerShift = (instruction & (1u << 4u)) != 0;
    uint32_t amount = (instruction >> 7u) & 0x1Fu;

    if (registerShift) {
      if ((instruction & (1u << 7u)) != 0) {
        undefinedInstruction();
        return;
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
              shifted = {value >> amount, ((value >> (amount - 1u)) & 1u) != 0};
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
            shifted = {value << amount, ((value >> (32u - amount)) & 1u) != 0};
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
            const uint32_t fill = sign ? (~uint32_t{0} << (32u - amount)) : 0u;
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
    undefinedInstruction();
    return;
  }

  if (writesResult && rd == kPc && setFlags && !hasSpsr()) {
    lastStepFlushedPipeline_ = true;
    enterException(Mode::kUndefined, 0x04u, sequentialPc);
    return;
  }

  registers_[kPc] = sequentialPc;
  // TST/TEQ/CMP/CMN with Rd = PC restore CPSR from SPSR without branching.
  if (!writesResult && rd == kPc && setFlags && hasSpsr()) setCpsr(spsr());
  if (writesResult) {
    if (rd == kPc) {
      lastStepFlushedPipeline_ = true;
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

void ARM7TDMI::executeThumbInstruction(uint16_t instruction) {
  if (!thumbState()) {
    throw std::logic_error(
        "ARM7TDMI cannot execute a Thumb instruction in ARM state");
  }
  const uint32_t address = registers_[kPc];
  const uint32_t next = address + 2u;
  const uint32_t pipeline = address + 4u;
  const auto undefinedInstruction = [this, next]() {
    lastStepFlushedPipeline_ = true;
    enterException(Mode::kUndefined, 0x04u, next);
  };
  const auto readReg = [this, pipeline](uint32_t index) {
    return index == kPc ? (pipeline & ~3u) : registers_[index];
  };
  const auto read16 = [this](uint32_t a) {
    if (!read16_)
      throw std::logic_error("Thumb memory read requires bus callbacks");
    return read16_(a & ~1u);
  };
  const auto write16 = [this](uint32_t a, uint16_t value) {
    if (!write16_)
      throw std::logic_error("Thumb memory write requires bus callbacks");
    write16_(a, value);
  };
  const auto setArithmeticFlags = [this](const AddResult& result) {
    setNz(result.value);
    setCarry(result.carry);
    setOverflow(result.overflow);
  };
  const auto signExtend = [](uint32_t value, unsigned bits) {
    const uint32_t sign = 1u << (bits - 1u);
    return static_cast<int32_t>((value ^ sign) - sign);
  };

  // Shift by immediate, or add/subtract register/3-bit immediate.
  if ((instruction & 0xE000u) == 0x0000u) {
    const uint32_t op = (instruction >> 11u) & 0x3u;
    const uint32_t rd = instruction & 7u;
    const uint32_t rs = (instruction >> 3u) & 7u;
    const uint32_t amount = (instruction >> 6u) & 0x1Fu;
    const uint32_t value = registers_[rs];
    if (op < 3u) {
      uint32_t result = value;
      bool carry = flagC();
      if (op == 0u) {
        if (amount != 0u) {
          carry = ((value >> (32u - amount)) & 1u) != 0;
          result = value << amount;
        }
      } else if (op == 1u) {
        const uint32_t shift = amount == 0u ? 32u : amount;
        carry = ((value >> (shift - 1u)) & 1u) != 0;
        result = shift == 32u ? 0u : value >> shift;
      } else {
        const uint32_t shift = amount == 0u ? 32u : amount;
        const bool sign = (value & kFlagN) != 0;
        carry = ((value >> (shift - 1u)) & 1u) != 0;
        result =
            shift == 32u
                ? (sign ? ~0u : 0u)
                : static_cast<uint32_t>(static_cast<int32_t>(value) >> shift);
      }
      registers_[rd] = result;
      setNz(result);
      setCarry(carry);
    } else {
      const bool immediate = (instruction & (1u << 10u)) != 0;
      const bool subtract = (instruction & (1u << 9u)) != 0;
      const uint32_t operand = immediate ? ((instruction >> 6u) & 7u)
                                         : registers_[(instruction >> 6u) & 7u];
      const auto result = subtract ? addWithCarry(value, ~operand, true)
                                   : addWithCarry(value, operand, false);
      registers_[rd] = result.value;
      setArithmeticFlags(result);
    }
    registers_[kPc] = next;
    return;
  }

  // MOV/CMP/ADD/SUB immediate.
  if ((instruction & 0xE000u) == 0x2000u) {
    const uint32_t op = (instruction >> 11u) & 3u;
    const uint32_t rd = (instruction >> 8u) & 7u;
    const uint32_t imm = instruction & 0xFFu;
    const uint32_t lhs = registers_[rd];
    if (op == 0u) {
      registers_[rd] = imm;
      setNz(imm);
    } else if (op == 1u) {
      setArithmeticFlags(addWithCarry(lhs, ~imm, true));
    } else {
      const auto result = op == 2u ? addWithCarry(lhs, imm, false)
                                   : addWithCarry(lhs, ~imm, true);
      registers_[rd] = result.value;
      setArithmeticFlags(result);
    }
    registers_[kPc] = next;
    return;
  }

  // Thumb ALU operations (AND through MVN) and high-register operations/BX.
  if ((instruction & 0xFC00u) == 0x4000u) {
    const uint32_t op = (instruction >> 6u) & 0xFu;
    const uint32_t rd = instruction & 7u;
    const uint32_t rs = (instruction >> 3u) & 7u;
    const uint32_t lhs = registers_[rd], rhs = registers_[rs];
    uint32_t result = lhs;
    bool write = true;
    switch (op) {
      case 0:
        result = lhs & rhs;
        setNz(result);
        break;
      case 1:
        result = lhs ^ rhs;
        setNz(result);
        break;
      case 2: {
        const uint32_t n = rhs & 0xFFu;
        result = n >= 32 ? 0u : lhs << n;
        setNz(result);
        if (n) setCarry(n <= 32 ? ((lhs >> (32 - n)) & 1u) != 0 : false);
        break;
      }
      case 3: {
        const uint32_t n = rhs & 0xFFu;
        result = n >= 32 ? 0u : lhs >> n;
        setNz(result);
        if (n) setCarry(n <= 32 ? ((lhs >> (n - 1u)) & 1u) != 0 : false);
        break;
      }
      case 4: {
        const uint32_t n = rhs & 0xFFu;

        const uint32_t value = lhs;

        if (n == 0) {
          result = value;
        } else if (n >= 32) {
          result = (value & 0x80000000U) ? 0xFFFFFFFFU : 0U;
        } else {
          result = value >> n;

          if ((value & 0x80000000U) != 0) {
            result |= (~uint32_t{0}) << (32U - n);
          }
        }
        setNz(result);
        if (n)
          setCarry(n >= 32 ? (lhs & kFlagN) != 0
                           : ((lhs >> (n - 1u)) & 1u) != 0);
        break;
      }
      case 5: {
        const auto r = addWithCarry(lhs, rhs, flagC());
        result = r.value;
        setArithmeticFlags(r);
        break;
      }
      case 6: {
        const auto r = addWithCarry(lhs, ~rhs, flagC());
        result = r.value;
        setArithmeticFlags(r);
        break;
      }
      case 7: {
        const uint32_t n = rhs & 0xFFu;
        result = std::rotr(lhs, static_cast<int>(n & 31u));
        setNz(result);
        if (n) setCarry((result & kFlagN) != 0);
        break;
      }
      case 8:
        result = lhs & rhs;
        setNz(result);
        write = false;
        break;
      case 9: {
        const auto r = addWithCarry(0, ~rhs, true);
        result = r.value;
        setArithmeticFlags(r);
        break;
      }
      case 10: {
        const auto r = addWithCarry(lhs, ~rhs, true);
        result = r.value;
        setArithmeticFlags(r);
        write = false;
        break;
      }
      case 11: {
        const auto r = addWithCarry(lhs, rhs, false);
        result = r.value;
        setArithmeticFlags(r);
        write = false;
        break;
      }
      case 12:
        result = lhs | rhs;
        setNz(result);
        break;
      case 13: {
        const unsigned multiplyCycles = multiplyInternalCycles(rhs, false);
        if (multiplyCycles > lastStepCycles_ && internalCycleCallback_)
          internalCycleCallback_(multiplyCycles - lastStepCycles_);
        lastStepCycles_ = multiplyCycles;
        result = lhs * rhs;
        setNz(result);
        break;
      }
      case 14:
        result = lhs & ~rhs;
        setNz(result);
        break;
      case 15:
        result = ~rhs;
        setNz(result);
        break;
    }
    if (write) registers_[rd] = result;
    registers_[kPc] = next;
    return;
  }

  // High-register ADD/CMP/MOV and BX.
  if ((instruction & 0xFC00u) == 0x4400u) {
    const uint32_t op = (instruction >> 8u) & 3u;
    const uint32_t rd = (instruction & 7u) | ((instruction >> 4u) & 8u);
    const uint32_t rs = (instruction >> 3u) & 15u;
    // Only BX aligns PC; the other high-register forms see address + 4.
    const uint32_t lhs = rd == kPc ? pipeline : registers_[rd];
    const uint32_t rhs =
        rs == kPc ? (op == 3u ? pipeline & ~3u : pipeline) : registers_[rs];
    if (op == 0u) {
      const uint32_t value = lhs + rhs;
      if (rd == kPc) {
        lastStepFlushedPipeline_ = true;
        registers_[kPc] = value & ~1u;
      } else {
        registers_[rd] = value;
        registers_[kPc] = next;
      }
    } else if (op == 1u) {
      setArithmeticFlags(addWithCarry(lhs, ~rhs, true));
      registers_[kPc] = next;
    } else if (op == 2u) {
      if (rd == kPc) {
        lastStepFlushedPipeline_ = true;
        registers_[kPc] = rhs & ~1u;
      } else {
        registers_[rd] = rhs;
        registers_[kPc] = next;
      }
    } else {
      lastStepFlushedPipeline_ = true;
      const bool targetThumb = (rhs & 1u) != 0;
      cpsr_ = targetThumb ? (cpsr_ | kFlagT) : (cpsr_ & ~kFlagT);
      registers_[kPc] = rhs & (targetThumb ? ~1u : ~3u);
    }
    return;
  }

  // PUSH/POP register lists (optional LR/PC bit).
  if ((instruction & 0xF600u) == 0xB400u) {
    if (!read32_ || !write32_)
      throw std::logic_error("Thumb PUSH/POP requires memory callbacks");
    const bool pop = (instruction & (1u << 11u)) != 0,
               extra = (instruction & (1u << 8u)) != 0;
    uint32_t list = instruction & 0xFFu;
    if (extra) list |= 1u << (pop ? kPc : kLr);
    if (list == 0) {
      undefinedInstruction();
      return;
    }
    uint32_t address = registers_[kSp];
    if (!pop) {
      const uint32_t count = std::popcount(list);
      address -= count * 4u;
      pendingAbortWritebackValid_ = true;
      pendingAbortWritebackRegister_ = kSp;
      pendingAbortWritebackValue_ = address;
      uint32_t cursor = address;
      std::exception_ptr dataAbort;
      for (uint32_t r = 0; r < 16; r++) {
        if ((list & (1u << r)) == 0) continue;
        try {
          write32_(cursor, readReg(r));
        } catch (const MemoryAccessFault&) {
          if (!dataAbort) dataAbort = std::current_exception();
        }
        cursor += 4u;
      }
      if (dataAbort) std::rethrow_exception(dataAbort);
      registers_[kSp] = address;
      pendingAbortWritebackValid_ = false;
      registers_[kPc] = next;
    } else {
      pendingAbortWritebackValid_ = true;
      pendingAbortWritebackRegister_ = kSp;
      pendingAbortWritebackValue_ =
          address + 4u * std::popcount(list);
      std::exception_ptr dataAbort;
      for (uint32_t r = 0; r < 16; r++) {
        if ((list & (1u << r)) == 0) continue;
        uint32_t value = 0;
        try {
          value = read32_(address);
        } catch (const MemoryAccessFault&) {
          if (!dataAbort) dataAbort = std::current_exception();
        }
        if (!dataAbort) {
          if (r == kPc) {
            lastStepFlushedPipeline_ = true;
            registers_[kPc] = value & ~1u;
          } else {
            registers_[r] = value;
          }
        }
        address += 4u;
      }
      if (dataAbort) std::rethrow_exception(dataAbort);
      registers_[kSp] = address;
      pendingAbortWritebackValid_ = false;
      if (!(list & (1u << kPc))) registers_[kPc] = next;
    }
    return;
  }

  // Thumb multiple load/store (LDMIA/STMIA).
  if ((instruction & 0xF000u) == 0xC000u) {
    if (!read32_ || !write32_)
      throw std::logic_error(
          "Thumb multiple transfer requires memory callbacks");
    const bool load = (instruction & (1u << 11u)) != 0;
    const uint32_t rb = (instruction >> 8u) & 7u, list = instruction & 0xFFu;
    const uint32_t base = registers_[rb];
    if (list == 0) {
      pendingAbortWritebackValid_ = true;
      pendingAbortWritebackRegister_ = rb;
      pendingAbortWritebackValue_ = base + 0x40u;
      registers_[rb] = base + 0x40u;
      if (load) {
        lastStepFlushedPipeline_ = true;
        registers_[kPc] = read32_(base & ~3u) & ~1u;
      } else {
        write32_(base & ~3u, next + 4u);
        registers_[kPc] = next;
      }
      pendingAbortWritebackValid_ = false;
      return;
    }
    const uint32_t finalBase = base + 4u * std::popcount(list);
    pendingAbortWritebackValid_ = true;
    pendingAbortWritebackRegister_ = rb;
    pendingAbortWritebackValue_ = finalBase;
    uint32_t address = base;
    std::exception_ptr dataAbort;
    for (uint32_t r = 0; r < 8; r++) {
      if ((list & (1u << r)) == 0) continue;
      if (load) {
        uint32_t value = 0;
        try {
          value = read32_(address & ~3u);
        } catch (const MemoryAccessFault&) {
          if (!dataAbort) dataAbort = std::current_exception();
        }
        if (!dataAbort) registers_[r] = value;
      } else {
        const uint32_t value =
            r == rb && (list & ((1u << rb) - 1u)) != 0
                ? finalBase
                : registers_[r];
        try {
          write32_(address & ~3u, value);
        } catch (const MemoryAccessFault&) {
          if (!dataAbort) dataAbort = std::current_exception();
        }
      }
      address += 4u;
    }
    if (dataAbort) std::rethrow_exception(dataAbort);
    if (!load || (list & (1u << rb)) == 0)
      registers_[rb] = finalBase;
    pendingAbortWritebackValid_ = false;
    registers_[kPc] = next;
    return;
  }

  // Register-offset word, byte, halfword and signed transfers.
  if ((instruction & 0xF000u) == 0x5000u) {
    if (!read8_ || !write8_)
      throw std::logic_error("Thumb register transfer requires byte callbacks");
    // Bits 11..9 select STR, STRH, STRB, LDSB, LDR, LDRH, LDRB and LDSH.
    const uint32_t op = (instruction >> 9u) & 7u;
    const uint32_t ro = (instruction >> 6u) & 7u, rb = (instruction >> 3u) & 7u,
                   rd = instruction & 7u;
    const uint32_t address = registers_[rb] + registers_[ro];
    switch (op) {
      case 0:
        if (!write32_)
          throw std::logic_error("Thumb STR requires word callback");
        write32_(busAddress(address, 4u), registers_[rd]);
        break;
      case 1:
        write16(busAddress(address, 2u), static_cast<uint16_t>(registers_[rd]));
        break;
      case 2:
        write8_(address, static_cast<uint8_t>(registers_[rd]));
        break;
      case 3:
        registers_[rd] = static_cast<uint32_t>(
            static_cast<int32_t>(static_cast<int8_t>(read8_(address))));
        break;
      case 4:
        if (!read32_)
          throw std::logic_error("Thumb LDR requires word callback");
        registers_[rd] = std::rotr(read32_(busAddress(address, 4u)),
                                   static_cast<int>((address & 3u) * 8u));
        break;
      case 5:
        registers_[rd] = std::rotr(uint32_t{read16(address & ~1u)},
                                   static_cast<int>((address & 1u) * 8u));
        break;
      case 6:
        registers_[rd] = read8_(address);
        break;
      default:
        registers_[rd] = static_cast<uint32_t>(
            (address & 1u) != 0
                ? int32_t{static_cast<int8_t>(read8_(address))}
                : int32_t{static_cast<int16_t>(read16(address))});
        break;
    }
    registers_[kPc] = next;
    return;
  }

  // PC-relative literal load.
  if ((instruction & 0xF800u) == 0x4800u) {
    if (!read32_)
      throw std::logic_error("Thumb LDR literal requires bus callbacks");
    const uint32_t rd = (instruction >> 8u) & 7u, addressBase = pipeline & ~3u;
    registers_[rd] = read32_(addressBase + ((instruction & 0xFFu) << 2u));
    registers_[kPc] = next;
    return;
  }

  // Immediate word/byte transfers and halfword transfers.
  if ((instruction & 0xE000u) == 0x6000u) {
    if (!read8_ || !read32_ || !write8_ || !write32_)
      throw std::logic_error("Thumb load/store requires bus callbacks");
    const bool byte = (instruction & (1u << 12u)) != 0,
               load = (instruction & (1u << 11u)) != 0;
    const uint32_t imm = (instruction >> 6u) & 31u,
                   rb = (instruction >> 3u) & 7u, rd = instruction & 7u;
    const uint32_t a = registers_[rb] + (byte ? imm : (imm << 2u));
    if (load)
      registers_[rd] =
          byte ? read8_(a)
               : std::rotr(read32_(a & ~3u), static_cast<int>((a & 3u) * 8u));
    else if (byte)
      write8_(a, static_cast<uint8_t>(registers_[rd]));
    else
      write32_(busAddress(a, 4u), registers_[rd]);
    registers_[kPc] = next;
    return;
  }
  if ((instruction & 0xF000u) == 0x8000u) {
    if (!read8_ || !write8_)
      throw std::logic_error("Thumb halfword transfer requires bus callbacks");
    const bool load = (instruction & (1u << 11u)) != 0;
    const uint32_t a = registers_[(instruction >> 3u) & 7u] +
                       (((instruction >> 6u) & 31u) << 1u),
                   rd = instruction & 7u;
    if ((a & 1u) != 0u) {
      // The ARM7TDMI data sheet defines odd-address halfword accesses as
      // Unpredictable; do not silently align the address down.
      undefinedInstruction();
      return;
    }
    if (load)
      registers_[rd] = read16(a);
    else
      write16(a, static_cast<uint16_t>(registers_[rd]));
    registers_[kPc] = next;
    return;
  }

  // SP-relative load/store and address generation.
  if ((instruction & 0xF000u) == 0x9000u) {
    if (!read32_ || !write32_)
      throw std::logic_error("Thumb SP transfer requires bus callbacks");
    const bool load = (instruction & (1u << 11u)) != 0;
    const uint32_t rd = (instruction >> 8u) & 7u,
                   a = registers_[kSp] + ((instruction & 0xFFu) << 2u);
    if (load)
      registers_[rd] =
          std::rotr(read32_(a & ~3u), static_cast<int>((a & 3u) * 8u));
    else
      write32_(busAddress(a, 4u), registers_[rd]);
    registers_[kPc] = next;
    return;
  }
  if ((instruction & 0xF000u) == 0xA000u) {
    const uint32_t rd = (instruction >> 8u) & 7u,
                   base = (instruction & (1u << 11u)) ? registers_[kSp]
                                                      : (pipeline & ~3u);
    registers_[rd] = base + ((instruction & 0xFFu) << 2u);
    registers_[kPc] = next;
    return;
  }
  if ((instruction & 0xFF00u) == 0xB000u) {
    const uint32_t offset = (instruction & 0x7Fu) << 2u;
    registers_[kSp] = (instruction & (1u << 7u)) ? registers_[kSp] - offset
                                                 : registers_[kSp] + offset;
    registers_[kPc] = next;
    return;
  }

  // Conditional branch and SWI.
  if ((instruction & 0xF000u) == 0xD000u) {
    const uint32_t cond = (instruction >> 8u) & 0xFu;
    if (cond == 0xFu) {
      registers_[kPc] = next;
      if (softwareInterrupt_ && softwareInterrupt_(instruction & 0xFFu)) return;
      lastStepFlushedPipeline_ = true;
      enterException(Mode::kSupervisor, 0x08u, next);
      return;
    }
    if (cond == 0xEu) {
      lastStepFlushedPipeline_ = true;
      enterException(Mode::kUndefined, 0x04u, next);
      return;
    }
    if (conditionPassed(static_cast<Condition>(cond))) {
      lastStepFlushedPipeline_ = true;
      registers_[kPc] = pipeline + static_cast<uint32_t>(
                                       signExtend(instruction & 0xFFu, 8) * 2);
    } else
      registers_[kPc] = next;
    return;
  }
  if ((instruction & 0xF800u) == 0xE000u) {
    lastStepFlushedPipeline_ = true;
    registers_[kPc] = pipeline + static_cast<uint32_t>(
                                     signExtend(instruction & 0x7FFu, 11) * 2);
    return;
  }

  // Thumb BL is a two-halfword sequence.
  if ((instruction & 0xF800u) == 0xF000u) {
    const int32_t high = signExtend(instruction & 0x7FFu, 11) * 4096;
    registers_[kLr] = pipeline + static_cast<uint32_t>(high);
    registers_[kPc] = next;
    return;
  }
  if ((instruction & 0xF800u) == 0xF800u) {
    lastStepFlushedPipeline_ = true;
    const uint32_t target = registers_[kLr] + ((instruction & 0x7FFu) << 1u);
    registers_[kLr] = next | 1u;
    registers_[kPc] = target & ~1u;
    return;
  }

  // Unallocated Thumb encodings raise the architectural Undefined exception.
  lastStepFlushedPipeline_ = true;
  enterException(Mode::kUndefined, 0x04u, next);
}

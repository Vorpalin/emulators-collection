#include "emulators/cpu/nds_arm9/NDSARM9.hh"

#include <algorithm>
#include <array>
#include <bit>
#include <stdexcept>
#include <utility>

namespace {
constexpr uint32_t kN = 1u << 31u;
constexpr uint32_t kZ = 1u << 30u;
constexpr uint32_t kC = 1u << 29u;
constexpr uint32_t kV = 1u << 28u;
constexpr uint32_t kT = 1u << 5u;
constexpr uint32_t kPc = 15u;

uint32_t arithmeticShiftRight(uint32_t value, unsigned amount) {
  if (amount == 0u) return value;
  const bool negative = (value & kN) != 0u;
  if (amount >= 32u) return negative ? 0xFFFFFFFFu : 0u;
  const uint32_t shifted = value >> amount;
  return negative ? shifted | (~uint32_t{0} << (32u - amount)) : shifted;
}
}

NDSARM9::NDSARM9() { reset(); }

NDSARM9::~NDSARM9() {
  if (cp15_ != nullptr) cp15_->setWaitForInterrupt({});
}

void NDSARM9::attachCP15(NDSCP15& cp15) {
  if (cp15_ != nullptr && cp15_ != &cp15)
    cp15_->setWaitForInterrupt({});
  cp15_ = &cp15;
  cp15_->setWaitForInterrupt([this] { waitingForInterrupt_ = true; });
}

void NDSARM9::reset() {
  undefinedCount_ = 0;
  firstUndefinedPc_ = 0;
  exceptionBase_ = 0;
  state_.reset();
  pipelineFlushed_ = false;
  irqLine_ = false;
  fiqLine_ = false;
  forceUserAccess_ = false;
  lastAbortInfo_ = {};
  waitingForInterrupt_ = false;
  pendingAbortBaseRestoreValid_ = false;
  pendingAbortBaseRestoreRegister_ = 0;
  pendingAbortBaseRestoreValue_ = 0;
}

void NDSARM9::attachInterruptController(
    NDSInterruptController& interrupts) {
  interrupts_ = &interrupts;
  irqLine_ = interrupts_->irqLine(NDSInterruptController::Cpu::Arm9);
}

void NDSARM9::setMemoryCallbacks(Read8 read8, Read32 read32,
                                 Write8 write8, Write32 write32,
                                 Fetch32 fetch32) {
  if (!read8 || !read32 || !write8 || !write32)
    throw std::invalid_argument("NDSARM9 requires complete memory callbacks");
  read8_ = std::move(read8);
  read32_ = std::move(read32);
  write8_ = std::move(write8);
  write32_ = std::move(write32);
  fetch32_ = fetch32 ? std::move(fetch32) : read32_;
  // Drop the halfword path of a previously attached memory.
  write16_ = nullptr;
}

void NDSARM9::storeHalf(uint32_t address, uint16_t value) {
  // Video memory ignores byte writes, so halfwords must stay halfwords.
  if (write16_) {
    write16_(address & ~1u, value);
    return;
  }
  write8_(address, static_cast<uint8_t>(value));
  write8_(address + 1u, static_cast<uint8_t>(value >> 8u));
}

void NDSARM9::attachMemory(NDSARM9Memory& memory) {
  setMemoryCallbacks(
      [this, &memory](uint32_t address) { return memory.read8(address, (state_.mode() != NDSARM9State::Mode::User && !forceUserAccess_)); },
      [this, &memory](uint32_t address) { return memory.read32(address, (state_.mode() != NDSARM9State::Mode::User && !forceUserAccess_)); },
      [this, &memory](uint32_t address, uint8_t value) {
        memory.write8(address, value, (state_.mode() != NDSARM9State::Mode::User && !forceUserAccess_));
      },
      [this, &memory](uint32_t address, uint32_t value) {
        memory.write32(address, value, (state_.mode() != NDSARM9State::Mode::User && !forceUserAccess_));
      },
      [this, &memory](uint32_t address) { return memory.fetch32(address, (state_.mode() != NDSARM9State::Mode::User && !forceUserAccess_)); });
  write16_ = [this, &memory](uint32_t address, uint16_t value) {
    memory.write16(address, value, (state_.mode() != NDSARM9State::Mode::User && !forceUserAccess_));
  };
}

bool NDSARM9::conditionPassed(uint32_t condition) const {
  const uint32_t flags = state_.cpsr();
  const bool n = (flags & kN) != 0u;
  const bool z = (flags & kZ) != 0u;
  const bool c = (flags & kC) != 0u;
  const bool v = (flags & kV) != 0u;
  switch (condition & 0xFu) {
    case 0x0: return z;
    case 0x1: return !z;
    case 0x2: return c;
    case 0x3: return !c;
    case 0x4: return n;
    case 0x5: return !n;
    case 0x6: return v;
    case 0x7: return !v;
    case 0x8: return c && !z;
    case 0x9: return !c || z;
    case 0xA: return n == v;
    case 0xB: return n != v;
    case 0xC: return !z && n == v;
    case 0xD: return z || n != v;
    case 0xE: return true;
    default: return false;
  }
}

NDSARM9::ShifterResult NDSARM9::operand2(uint32_t instruction) const {
  const bool oldCarry = (state_.cpsr() & kC) != 0u;
  if ((instruction & (1u << 25u)) != 0u) {
    const unsigned rotate = ((instruction >> 8u) & 0xFu) * 2u;
    const uint32_t value = std::rotr(instruction & 0xFFu,
                                     static_cast<int>(rotate));
    return {value, rotate == 0u ? oldCarry : (value >> 31u) != 0u};
  }

  const unsigned rm = instruction & 0xFu;
  uint32_t value = rm == kPc ? state_.reg(kPc) + 8u : state_.reg(rm);
  const unsigned type = (instruction >> 5u) & 3u;
  const bool registerShift = (instruction & (1u << 4u)) != 0u;
  unsigned amount = registerShift
      ? (state_.reg((instruction >> 8u) & 0xFu) & 0xFFu)
      : ((instruction >> 7u) & 0x1Fu);

  if (registerShift && amount == 0u) return {value, oldCarry};
  if (!registerShift && amount == 0u) {
    if (type == 0u) return {value, oldCarry};
    if (type == 1u) amount = 32u;
    else if (type == 2u) amount = 32u;
    else {
      const uint32_t result = (uint32_t{oldCarry} << 31u) | (value >> 1u);
      return {result, (value & 1u) != 0u};
    }
  }

  switch (type) {
    case 0: // LSL
      if (amount < 32u)
        return {value << amount, ((value >> (32u - amount)) & 1u) != 0u};
      if (amount == 32u) return {0u, (value & 1u) != 0u};
      return {0u, false};
    case 1: // LSR
      if (amount < 32u)
        return {value >> amount, ((value >> (amount - 1u)) & 1u) != 0u};
      if (amount == 32u) return {0u, (value >> 31u) != 0u};
      return {0u, false};
    case 2: // ASR
      if (amount >= 32u) {
        const bool sign = (value >> 31u) != 0u;
        return {sign ? 0xFFFFFFFFu : 0u, sign};
      }
      return {arithmeticShiftRight(value, amount),
              ((value >> (amount - 1u)) & 1u) != 0u};
    default: // ROR
      amount &= 31u;
      if (amount == 0u) return {value, (value >> 31u) != 0u};
      value = std::rotr(value, static_cast<int>(amount));
      return {value, (value >> 31u) != 0u};
  }
}

void NDSARM9::writeResult(uint32_t rd, uint32_t value, bool setFlags,
                          bool carry, bool overflow, bool arithmetic) {
  if (rd == kPc) {
    if (setFlags) {
      if (state_.mode() == NDSARM9State::Mode::User ||
          state_.mode() == NDSARM9State::Mode::System) {
        undefinedInstruction();
        return;
      }
      const uint32_t saved = state_.spsr();
      if (!state_.setCpsr(saved)) {
        undefinedInstruction();
        return;
      }
    }
    const uint32_t alignment = (state_.cpsr() & kT) != 0u ? ~1u : ~3u;
    state_.setReg(kPc, value & alignment);
    pipelineFlushed_ = true;
    return;
  }
  state_.setReg(rd, value);
  if (!setFlags) return;
  uint32_t cpsr = state_.cpsr() & ~(kN | kZ);
  if ((value & kN) != 0u) cpsr |= kN;
  if (value == 0u) cpsr |= kZ;
  if (carry) cpsr |= kC;
  else cpsr &= ~kC;
  if (arithmetic) {
    if (overflow) cpsr |= kV;
    else cpsr &= ~kV;
  }
  if (!state_.setCpsr(cpsr))
    throw std::logic_error("internal ARM9 CPSR mode became invalid");
}

void NDSARM9::softwareInterrupt(uint32_t number, uint32_t returnAddress) {
  state_.setReg(kPc, returnAddress);
  if (swiHandler_ && swiHandler_(number)) return;
  state_.enterSoftwareInterrupt(returnAddress);
  state_.setReg(kPc, exceptionBase_ + 0x08u);
  pipelineFlushed_ = true;
}

void NDSARM9::undefinedInstruction() {
  const uint32_t pc = state_.reg(kPc);
  const bool thumb = (state_.cpsr() & kT) != 0u;
  if (undefinedCount_++ == 0u) firstUndefinedPc_ = pc;
  state_.enterUndefined(pc + (thumb ? 2u : 4u));
  state_.setReg(kPc, exceptionBase_ + 0x04u);
  pipelineFlushed_ = true;
}

bool NDSARM9::loadWritePc(uint32_t value) {
  // ARMv5T LDR/LDM/POP to PC performs interworking. Address bits [1:0]
  // == 10 are architecturally unpredictable and are rejected here.
  if ((value & 3u) == 2u) {
    undefinedInstruction();
    return false;
  }
  uint32_t cpsr = state_.cpsr() & ~kT;
  if ((value & 1u) != 0u) cpsr |= kT;
  if (!state_.setCpsr(cpsr))
    throw std::logic_error("PC load produced an invalid ARM9 CPSR");
  state_.setReg(kPc, value & ((cpsr & kT) != 0u ? ~1u : ~3u));
  pipelineFlushed_ = true;
  return true;
}

void NDSARM9::enterPrefetchAbort(uint32_t faultInstructionAddress) {
  // ARM946E-S prefetch-abort return sequence is SUBS pc, lr, #4.
  state_.enterPrefetchAbort(faultInstructionAddress + 4u);
  state_.setReg(kPc, exceptionBase_ + 0x0Cu);
  pipelineFlushed_ = true;
}

void NDSARM9::enterDataAbort(uint32_t faultInstructionAddress) {
  // ARM946E-S data-abort return sequence is SUBS pc, lr, #8.
  state_.enterDataAbort(faultInstructionAddress + 8u);
  state_.setReg(kPc, exceptionBase_ + 0x10u);
  pipelineFlushed_ = true;
}

unsigned NDSARM9::step() {
  pipelineFlushed_ = false;
  pendingAbortBaseRestoreValid_ = false;
  if (interrupts_ != nullptr)
    irqLine_ = interrupts_->irqLine(NDSInterruptController::Cpu::Arm9);
  if (waitingForInterrupt_) {
    if (!irqLine_ && !fiqLine_) return 1u;
    waitingForInterrupt_ = false;
  }
  if (!read32_)
    throw std::logic_error("NDSARM9 instruction bus is not attached");
  const uint32_t pc = state_.reg(kPc);
  const uint32_t cpsr = state_.cpsr();
  if (fiqLine_ && (cpsr & (1u << 6u)) == 0u) {
    state_.enterFiq(pc + 4u);
    state_.setReg(kPc, exceptionBase_ + 0x1Cu);
    pipelineFlushed_ = true;
    return 3u;
  }
  if (irqLine_ && (cpsr & (1u << 7u)) == 0u) {
    state_.enterIrq(pc + 4u);
    state_.setReg(kPc, exceptionBase_ + 0x18u);
    pipelineFlushed_ = true;
    return 3u;
  }
  try {
    if ((cpsr & kT) != 0u) {
      const uint32_t word = fetch32_(pc & ~3u);
      const uint16_t instruction =
          static_cast<uint16_t>(word >> ((pc & 2u) * 8u));
      executeThumbInstruction(instruction);
      return 1u;
    }
    executeArmInstruction(fetch32_(pc & ~3u));
    return 1u;
  } catch (const NDSARM9MemoryFault& fault) {
    lastAbortInfo_ = {fault.address(), fault.instructionFetch(),
                      fault.writeAccess(), true};
    if (!fault.instructionFetch() && pendingAbortBaseRestoreValid_)
      state_.setReg(pendingAbortBaseRestoreRegister_,
                    pendingAbortBaseRestoreValue_);
    pendingAbortBaseRestoreValid_ = false;
    if (fault.instructionFetch())
      enterPrefetchAbort(pc);
    else
      enterDataAbort(pc);
    return 3u;
  }
}


void NDSARM9::executeThumbInstruction(uint16_t instruction) {
  if ((state_.cpsr() & kT) == 0u)
    throw std::logic_error("cannot execute Thumb opcode while CPSR.T is clear");
  pipelineFlushed_ = false;
  const uint32_t pc = state_.reg(kPc), nextPc = pc + 2u;
  const auto setNZ = [this](uint32_t value) {
    uint32_t f=state_.cpsr()&~(kN|kZ);
    if(value&kN)f|=kN; if(value==0u)f|=kZ; state_.setCpsr(f);
  };
  const auto addFlags = [this](uint32_t a,uint32_t b,uint32_t r) {
    uint32_t f=state_.cpsr()&~(kN|kZ|kC|kV);
    if(r&kN)f|=kN; if(r==0u)f|=kZ;
    if(uint64_t{a}+b>0xFFFFFFFFull)f|=kC;
    if((~(a^b)&(a^r)&kN)!=0u)f|=kV; state_.setCpsr(f);
  };
  const auto subFlags = [this](uint32_t a,uint32_t b,uint32_t r) {
    uint32_t f=state_.cpsr()&~(kN|kZ|kC|kV);
    if(r&kN)f|=kN; if(r==0u)f|=kZ; if(a>=b)f|=kC;
    if(((a^b)&(a^r)&kN)!=0u)f|=kV; state_.setCpsr(f);
  };
  const auto branch=[this](uint32_t target){state_.setReg(kPc,target&~1u);pipelineFlushed_=true;};
  const auto read16=[this](uint32_t a){return uint32_t{read8_(a)}|(uint32_t{read8_(a+1u)}<<8u);};

  if((instruction&0xE000u)==0x0000u) {
    const unsigned op=(instruction>>11u)&3u, rd=instruction&7u, rs=(instruction>>3u)&7u;
    const uint32_t lhs=state_.reg(rs);
    if(op<3u) {
      unsigned amount=(instruction>>6u)&31u; uint32_t result=lhs;
      bool carry=(state_.cpsr()&kC)!=0u;
      if(op==0u) { if(amount){carry=((lhs>>(32u-amount))&1u)!=0u;result=lhs<<amount;} }
      else if(op==1u) { amount=amount?amount:32u;carry=((lhs>>(amount-1u))&1u)!=0u;result=amount==32u?0u:lhs>>amount; }
      else { amount=amount?amount:32u;carry=(lhs&kN)!=0u;result=arithmeticShiftRight(lhs,amount); }
      uint32_t f=state_.cpsr()&~(kN|kZ|kC);if(result&kN)f|=kN;if(!result)f|=kZ;if(carry)f|=kC;state_.setCpsr(f);state_.setReg(rd,result);
    } else {
      const bool imm=(instruction&(1u<<10u))!=0u, sub=(instruction&(1u<<9u))!=0u;
      const uint32_t rhs=imm?((instruction>>6u)&7u):state_.reg((instruction>>6u)&7u);
      const uint32_t result=sub?lhs-rhs:lhs+rhs;
      if(sub)subFlags(lhs,rhs,result);else addFlags(lhs,rhs,result);state_.setReg(rd,result);
    }
    state_.setReg(kPc,nextPc);return;
  }
  if((instruction&0xE000u)==0x2000u) {
    const unsigned op=(instruction>>11u)&3u,rd=(instruction>>8u)&7u;const uint32_t imm=instruction&255u,lhs=state_.reg(rd);
    if(op==0u){state_.setReg(rd,imm);setNZ(imm);}
    else if(op==1u)subFlags(lhs,imm,lhs-imm);
    else if(op==2u){const uint32_t r=lhs+imm;addFlags(lhs,imm,r);state_.setReg(rd,r);}
    else {const uint32_t r=lhs-imm;subFlags(lhs,imm,r);state_.setReg(rd,r);}
    state_.setReg(kPc,nextPc);return;
  }
  if((instruction&0xFC00u)==0x4000u) {
    const unsigned op=(instruction>>6u)&15u,rd=instruction&7u,rs=(instruction>>3u)&7u;
    const uint32_t a=state_.reg(rd),b=state_.reg(rs);uint32_t r=a;bool write=true;
    switch(op){
      case 0:r=a&b;break;case 1:r=a^b;break;
      case 2:{const unsigned n=b&255u;r=n>=32u?0u:a<<n;if(n!=0u){uint32_t f=state_.cpsr()&~kC;if(n<=32u&&((a>>(32u-n))&1u))f|=kC;state_.setCpsr(f);}break;}
      case 3:{const unsigned n=b&255u;r=n>=32u?0u:a>>n;if(n!=0u){uint32_t f=state_.cpsr()&~kC;if(n<=32u&&((a>>(n-1u))&1u))f|=kC;state_.setCpsr(f);}break;}
      case 4:{const unsigned n=b&255u;r=arithmeticShiftRight(a,n);if(n!=0u){uint32_t f=state_.cpsr()&~kC;if((a&kN)!=0u)f|=kC;state_.setCpsr(f);}break;}
      case 5:{const uint32_t c=(state_.cpsr()&kC)!=0u;const uint64_t sum=uint64_t{a}+b+c;r=static_cast<uint32_t>(sum);uint32_t f=state_.cpsr()&~(kN|kZ|kC|kV);if(r&kN)f|=kN;if(!r)f|=kZ;if(sum>>32u)f|=kC;if((~(a^b)&(a^r)&kN)!=0u)f|=kV;state_.setCpsr(f);break;}
      case 6:{
        const uint32_t borrow=(state_.cpsr()&kC)?0u:1u;
        r=a-b-borrow;
        const uint64_t subtrahend=uint64_t{b}+borrow;
        const int64_t signedResult=static_cast<int64_t>(static_cast<int32_t>(a))-
            static_cast<int64_t>(static_cast<int32_t>(b))-borrow;
        uint32_t f=state_.cpsr()&~(kN|kZ|kC|kV);
        if(r&kN)f|=kN;if(!r)f|=kZ;
        if(uint64_t{a}>=subtrahend)f|=kC;
        if(signedResult>INT32_MAX||signedResult<INT32_MIN)f|=kV;
        state_.setCpsr(f);break;
      }
      case 7:{
        const unsigned n=b&255u;
        r=std::rotr(a,static_cast<int>(n&31u));
        if(n>0u){
          uint32_t f=state_.cpsr()&~kC;
          if(r&kN)f|=kC;
          state_.setCpsr(f);
        }
        break;
      }
      case 8:r=a&b;write=false;break;case 9:r=0u-b;break;
      case 10:r=a-b;write=false;break;case 11:r=a+b;write=false;break;
      case 12:r=a|b;break;case 13:r=a*b;break;case 14:r=a&~b;break;default:r=~b;break;
    }
    if(op!=5u&&op!=6u){
      if(op==9u)subFlags(0u,b,r);
      else if(op==10u)subFlags(a,b,r);
      else if(op==11u)addFlags(a,b,r);
      else setNZ(r);
    }
    if(write)state_.setReg(rd,r);state_.setReg(kPc,nextPc);return;
  }
  if((instruction&0xFC00u)==0x4400u) {
    const unsigned op=(instruction>>8u)&3u,rd=(instruction&7u)|((instruction>>4u)&8u),rs=((instruction>>3u)&15u);
    const uint32_t a=rd==kPc?pc+4u:state_.reg(rd),b=rs==kPc?pc+4u:state_.reg(rs);
    if(op==3u){uint32_t f=state_.cpsr()&~kT;if(b&1u)f|=kT;state_.setCpsr(f);state_.setReg(kPc,b&((f&kT)?~1u:~3u));pipelineFlushed_=true;return;}
    const uint32_t r=op==0u?a+b:op==1u?a-b:b;
    if(op==1u){
      subFlags(a,b,r);
      state_.setReg(kPc,nextPc);
      return;
    }
    if(rd==kPc)branch(r);
    else {state_.setReg(rd,r);state_.setReg(kPc,nextPc);}
    return;
  }
  if((instruction&0xF800u)==0x4800u){const unsigned rd=(instruction>>8u)&7u;const uint32_t a=((pc+4u)&~3u)+((instruction&255u)<<2u);state_.setReg(rd,read32_(a));state_.setReg(kPc,nextPc);return;}
  // Thumb register-offset transfers (STR/STRH/STRB/LDSB/LDR/LDRH/LDRB/LDSH).
  if((instruction&0xF000u)==0x5000u){
    const unsigned op=(instruction>>9u)&7u,ro=(instruction>>6u)&7u;
    const unsigned rb=(instruction>>3u)&7u,rd=instruction&7u;
    const uint32_t address=state_.reg(rb)+state_.reg(ro);
    switch(op){
      case 0u: // STR
        write32_(address&~3u,state_.reg(rd));
        break;
      case 1u: { // STRH
        const uint32_t value=state_.reg(rd);
        storeHalf(address,static_cast<uint16_t>(value));
        break;
      }
      case 2u: // STRB
        write8_(address,static_cast<uint8_t>(state_.reg(rd)));
        break;
      case 3u: // LDSB
        state_.setReg(rd,(read8_(address)^0x80u)-0x80u);
        break;
      case 4u: // LDR
        state_.setReg(rd,std::rotr(read32_(address&~3u),
                                   static_cast<int>((address&3u)*8u)));
        break;
      case 5u: // LDRH
        state_.setReg(rd,read16(address&~1u));
        break;
      case 6u: // LDRB
        state_.setReg(rd,read8_(address));
        break;
      default: // LDSH; odd addresses use the signed-byte transfer.
        if((address&1u)!=0u)
          state_.setReg(rd,(read8_(address)^0x80u)-0x80u);
        else
          state_.setReg(rd,(read16(address)^0x8000u)-0x8000u);
        break;
    }
    state_.setReg(kPc,nextPc);
    return;
  }
  if((instruction&0xE000u)==0x6000u){
    const bool byte=(instruction&(1u<<12u))!=0u,load=(instruction&(1u<<11u))!=0u;const unsigned imm=(instruction>>6u)&31u,rb=(instruction>>3u)&7u,rd=instruction&7u;
    const uint32_t a=state_.reg(rb)+(byte?imm:imm<<2u);
    if(load){if(byte)state_.setReg(rd,read8_(a));else state_.setReg(rd,std::rotr(read32_(a&~3u),static_cast<int>((a&3u)*8u)));}
    else if(byte)write8_(a,static_cast<uint8_t>(state_.reg(rd)));else write32_(a&~3u,state_.reg(rd));
    state_.setReg(kPc,nextPc);return;
  }
  if((instruction&0xF000u)==0x8000u){const bool load=(instruction&(1u<<11u))!=0u;const unsigned rb=(instruction>>3u)&7u,rd=instruction&7u;const uint32_t a=state_.reg(rb)+(((instruction>>6u)&31u)<<1u);if(load)state_.setReg(rd,read16(a&~1u));else{const uint32_t v=state_.reg(rd);storeHalf(a,static_cast<uint16_t>(v));}state_.setReg(kPc,nextPc);return;}
  if((instruction&0xF000u)==0x9000u){const bool load=(instruction&(1u<<11u))!=0u;const unsigned rd=(instruction>>8u)&7u;const uint32_t a=state_.reg(13)+((instruction&255u)<<2u);if(load)state_.setReg(rd,read32_(a));else write32_(a,state_.reg(rd));state_.setReg(kPc,nextPc);return;}
  if((instruction&0xF000u)==0xA000u){const unsigned rd=(instruction>>8u)&7u;const uint32_t base=(instruction&(1u<<11u))?state_.reg(13):((pc+4u)&~3u);state_.setReg(rd,base+((instruction&255u)<<2u));state_.setReg(kPc,nextPc);return;}
  if((instruction&0xFF00u)==0xB000u){const uint32_t off=(instruction&127u)<<2u;state_.setReg(13,(instruction&(1u<<7u))?state_.reg(13)-off:state_.reg(13)+off);state_.setReg(kPc,nextPc);return;}
  if((instruction&0xF600u)==0xB400u){
    const bool pop=(instruction&(1u<<11u))!=0u,extra=(instruction&(1u<<8u))!=0u;const uint32_t list=instruction&255u;const unsigned count=std::popcount(list)+unsigned(extra);uint32_t a=pop?state_.reg(13):state_.reg(13)-count*4u;
    for(unsigned r=0;r<8u;++r)if(list&(1u<<r)){if(pop)state_.setReg(r,read32_(a));else write32_(a,state_.reg(r));a+=4u;}
    if(extra){if(pop){if(!loadWritePc(read32_(a)))return;}else write32_(a,state_.reg(14));a+=4u;}
    state_.setReg(13,pop?state_.reg(13)+count*4u:state_.reg(13)-count*4u);if(!pipelineFlushed_)state_.setReg(kPc,nextPc);return;
  }
  if((instruction&0xF000u)==0xC000u){
    const bool load=(instruction&(1u<<11u))!=0u;
    const unsigned rb=(instruction>>8u)&7u;
    const uint32_t list=instruction&255u;
    const uint32_t base=state_.reg(rb);
    if(load&&(list&(1u<<rb))!=0u){
      pendingAbortBaseRestoreValid_=true;
      pendingAbortBaseRestoreRegister_=rb;
      pendingAbortBaseRestoreValue_=base;
    }
    uint32_t address=base;
    for(unsigned r=0;r<8u;++r){
      if((list&(1u<<r))==0u)continue;
      if(load)state_.setReg(r,read32_(address));
      else write32_(address,state_.reg(r));
      address+=4u;
    }
    // Thumb LDMIA suppresses writeback when the base register is loaded
    // from the register list; the loaded value must remain in the base.
    if(!load||(list&(1u<<rb))==0u)state_.setReg(rb,address);
    pendingAbortBaseRestoreValid_=false;
    state_.setReg(kPc,nextPc);
    return;
  }
  if((instruction&0xF000u)==0xD000u){
    const unsigned cond=(instruction>>8u)&15u;if(cond==15u){softwareInterrupt(instruction&255u,nextPc);return;}if(cond==14u){undefinedInstruction();return;}
    if(conditionPassed(cond)){const int32_t off=static_cast<int8_t>(instruction&255u);branch(pc+4u+static_cast<uint32_t>(off*2));}else state_.setReg(kPc,nextPc);return;
  }
  // Thumb BL is encoded as a signed high-offset prefix followed by a
  // low-offset suffix. The prefix stages the partial target in LR.
  if((instruction&0xF800u)==0xF000u){
    int32_t high=instruction&0x07FFu;
    if(high&0x0400)high-=0x0800;
    state_.setReg(14,pc+4u+static_cast<uint32_t>(high*4096));
    state_.setReg(kPc,nextPc);
    return;
  }
  if((instruction&0xF800u)==0xF800u){
    const uint32_t target=state_.reg(14)+((instruction&0x07FFu)<<1u);
    state_.setReg(14,(pc+2u)|1u);
    branch(target);
    return;
  }
  // Thumb BLX (ARMv5T): the second halfword switches to ARM state.
  if((instruction&0xF800u)==0xE800u){
    const uint32_t target=(state_.reg(14)+((instruction&0x07FFu)<<1u))&~3u;
    state_.setReg(14,(pc+2u)|1u);
    state_.setCpsr(state_.cpsr()&~kT);
    state_.setReg(kPc,target);
    pipelineFlushed_=true;
    return;
  }
  // The Thumb BKPT encoding is also a Prefetch Abort on ARM946E-S.
  if ((instruction & 0xFF00u) == 0xBE00u) {
    enterPrefetchAbort(pc);
    return;
  }
  if((instruction&0xF800u)==0xE000u){int32_t off=instruction&0x7FFu;if(off&0x400)off-=0x800;branch(pc+4u+static_cast<uint32_t>(off*2));return;}
  state_.enterUndefined(nextPc);pipelineFlushed_=true;
}

void NDSARM9::executeArmInstruction(uint32_t instruction) {
  if ((state_.cpsr() & kT) != 0u)
    throw std::logic_error("cannot execute ARM opcode while CPSR.T is set");
  pipelineFlushed_ = false;
  const uint32_t pc = state_.reg(kPc);
  const uint32_t sequentialPc = pc + 4u;

  // BLX immediate is an unconditional ARMv5T encoding (cond=1111).
  if ((instruction & 0xFE000000u) == 0xFA000000u) {
    uint32_t displacement = ((instruction & 0x00FFFFFFu) << 2u) |
                            ((instruction >> 23u) & 0x2u);
    if ((displacement & (1u << 25u)) != 0u)
      displacement |= 0xFC000000u;
    state_.setReg(14, pc + 4u);
    state_.setCpsr(state_.cpsr() | kT);
    state_.setReg(kPc, (pc + 8u + displacement) & ~1u);
    pipelineFlushed_ = true;
    return;
  }

  // ARMv5TE PLD (Preload Data) is an unconditional hint. The ARM946E-S
  // model currently has no architecturally visible preload side effect, so
  // execute it as a NOP rather than incorrectly taking Undefined Instruction.
  // P=1, W=0 and Rd=PC identify the A1 PLD encoding; I/U and offset are free.
  if ((instruction & 0x0D70F000u) == 0x0550F000u) {
    state_.setReg(kPc, sequentialPc);
    return;
  }

  if ((instruction >> 28u) == 0xFu) {
    undefinedInstruction();
    return;
  }
  if (!conditionPassed(instruction >> 28u)) {
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // ARMv5T BKPT is reported through the Prefetch Abort vector.
  if ((instruction & 0x0FF000F0u) == 0x01200070u) {
    enterPrefetchAbort(pc);
    return;
  }

  // BLX register uses the current instruction set state for LR[0] and
  // exchanges to the state selected by Rm[0].
  if ((instruction & 0x0FFFFFF0u) == 0x012FFF30u) {
    const unsigned rm = instruction & 0xFu;
    const uint32_t target = rm == kPc ? pc + 8u : state_.reg(rm);
    state_.setReg(14, pc + 4u);
    uint32_t cpsr = state_.cpsr() & ~kT;
    if ((target & 1u) != 0u) cpsr |= kT;
    state_.setCpsr(cpsr);
    state_.setReg(kPc, target & ((cpsr & kT) != 0u ? ~1u : ~3u));
    pipelineFlushed_ = true;
    return;
  }

  // BX exchanges ARM/Thumb state and branches through Rm.
  if ((instruction & 0x0FFFFFF0u) == 0x012FFF10u) {
    const unsigned rm = instruction & 0xFu;
    const uint32_t target = rm == kPc ? pc + 8u : state_.reg(rm);
    uint32_t cpsr = state_.cpsr() & ~kT;
    if ((target & 1u) != 0u) cpsr |= kT;
    if (!state_.setCpsr(cpsr))
      throw std::logic_error("BX produced an invalid ARM9 CPSR");
    state_.setReg(kPc, target & ((cpsr & kT) != 0u ? ~1u : ~3u));
    pipelineFlushed_ = true;
    return;
  }

  // B and BL use a signed, word-scaled 24-bit displacement from PC+8.
  if ((instruction & 0x0E000000u) == 0x0A000000u) {
    const uint32_t immediate = instruction & 0x00FFFFFFu;
    int32_t displacement = static_cast<int32_t>(immediate);
    if ((immediate & 0x00800000u) != 0u) displacement -= 0x01000000;
    if ((instruction & (1u << 24u)) != 0u)
      state_.setReg(14, pc + 4u);
    state_.setReg(kPc, pc + 8u + static_cast<uint32_t>(displacement * 4));
    pipelineFlushed_ = true;
    return;
  }

  // MRS reads CPSR or the current exception mode's SPSR.
  if ((instruction & 0x0FBF0FFFu) == 0x010F0000u) {
    const bool savedStatus = (instruction & (1u << 22u)) != 0u;
    const unsigned rd = (instruction >> 12u) & 0xFu;
    if (rd == kPc) {
      undefinedInstruction();
      return;
    }
    if (savedStatus && (state_.mode() == NDSARM9State::Mode::User ||
                        state_.mode() == NDSARM9State::Mode::System)) {
      undefinedInstruction();
      return;
    }
    state_.setReg(rd, savedStatus ? state_.spsr() : state_.cpsr());
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // MSR writes selected CPSR/SPSR byte fields. User mode may only update
  // the condition flags; control, extension and status fields are privileged.
  const bool msrRegister = (instruction & 0x0FB0FFF0u) == 0x0120F000u;
  const bool msrImmediate = (instruction & 0x0FB0F000u) == 0x0320F000u;
  if (msrRegister || msrImmediate) {
    const bool savedStatus = (instruction & (1u << 22u)) != 0u;
    const unsigned fieldMask = (instruction >> 16u) & 0xFu;
    uint32_t source = 0u;
    if (msrImmediate) {
      const unsigned rotate = ((instruction >> 8u) & 0xFu) * 2u;
      source = std::rotr(instruction & 0xFFu, static_cast<int>(rotate));
    } else {
      const unsigned rm = instruction & 0xFu;
      source = rm == kPc ? pc + 8u : state_.reg(rm);
    }

    uint32_t byteMask = 0u;
    if ((fieldMask & 1u) != 0u) byteMask |= 0x000000FFu;
    if ((fieldMask & 2u) != 0u) byteMask |= 0x0000FF00u;
    if ((fieldMask & 4u) != 0u) byteMask |= 0x00FF0000u;
    if ((fieldMask & 8u) != 0u) byteMask |= 0xFF000000u;

    if (savedStatus) {
      const uint32_t updated = (state_.spsr() & ~byteMask) |
                               (source & byteMask);
      if (!state_.setSpsr(updated)) {
        undefinedInstruction();
        return;
      }
    } else {
      if (state_.mode() == NDSARM9State::Mode::User)
        byteMask &= 0xFF000000u;
      // ARMv5TE, like ARMv4T, does not permit MSR to force CPSR.T.
      // A requested state change is architecturally Unpredictable; take a
      // deterministic Undefined trap rather than changing the pipeline state.
      if ((byteMask & kT) != 0u &&
          ((source ^ state_.cpsr()) & kT) != 0u) {
        undefinedInstruction();
        return;
      }
      const uint32_t updated = (state_.cpsr() & ~byteMask) |
                               (source & byteMask);
      if (!state_.setCpsr(updated)) {
        undefinedInstruction();
        return;
      }
    }
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // ARMv5TE saturating arithmetic: QADD, QSUB, QDADD and QDSUB.
  // The Q flag is sticky and is set if either stage of a saturating
  // double-add/subtract operation clamps its intermediate or final result.
  if ((instruction & 0x0F900FF0u) == 0x01000050u) {
    const unsigned operation = (instruction >> 21u) & 3u;
    const unsigned rn = (instruction >> 16u) & 0xFu;
    const unsigned rd = (instruction >> 12u) & 0xFu;
    const unsigned rm = instruction & 0xFu;
    if (rn == kPc || rd == kPc || rm == kPc) {
      undefinedInstruction();
      return;
    }

    constexpr int64_t kSignedMin = -0x80000000LL;
    constexpr int64_t kSignedMax = 0x7FFFFFFFLL;
    bool saturated = false;
    const auto saturate = [&saturated](int64_t value) -> int32_t {
      if (value > kSignedMax) {
        saturated = true;
        return static_cast<int32_t>(kSignedMax);
      }
      if (value < kSignedMin) {
        saturated = true;
        return static_cast<int32_t>(kSignedMin);
      }
      return static_cast<int32_t>(value);
    };

    const int64_t lhs = static_cast<int32_t>(state_.reg(rn));
    const int64_t rhs = static_cast<int32_t>(state_.reg(rm));
    if (operation == 1u || operation == 3u) {
      // QDADD/QDSUB saturate the doubled Rm operand before the
      // second saturating operation.
      const int32_t doubled = saturate(rhs * 2);
      const int64_t adjusted = doubled;
      const int32_t result = saturate(
          operation == 1u ? lhs + adjusted : lhs - adjusted);
      state_.setReg(rd, static_cast<uint32_t>(result));
    } else {
      // Operation 00 is QADD; operation 10 is QSUB.
      const int32_t result = saturate(
          operation == 0u ? lhs + rhs : lhs - rhs);
      state_.setReg(rd, static_cast<uint32_t>(result));
    }
    if (saturated) state_.setCpsr(state_.cpsr() | (1u << 27u));
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // ARMv5TE signed halfword multiply instructions.
  const auto signedHalf = [](uint32_t value, bool high) -> int32_t {
    const uint16_t bits =
        static_cast<uint16_t>(value >> (high ? 16u : 0u));
    return static_cast<int16_t>(bits);
  };

  // SMULxy: signed 16x16 -> 32, no flags.
  if ((instruction & 0x0FF0F090u) == 0x01600080u) {
    const unsigned rd = (instruction >> 16u) & 0xFu;
    const unsigned rs = (instruction >> 8u) & 0xFu;
    const unsigned rm = instruction & 0xFu;
    if (rd == kPc || rs == kPc || rm == kPc) {
      undefinedInstruction();
      return;
    }
    const int64_t product =
        int64_t{signedHalf(state_.reg(rm), (instruction & 0x20u) != 0u)} *
        signedHalf(state_.reg(rs), (instruction & 0x40u) != 0u);
    state_.setReg(rd, static_cast<uint32_t>(product));
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // SMLAxy: signed 16x16 plus a signed 32-bit accumulator. Q is sticky
  // and reports overflow in the accumulation; the result wraps modulo 2^32.
  if ((instruction & 0x0FF00090u) == 0x01000080u) {
    const unsigned rd = (instruction >> 16u) & 0xFu;
    const unsigned ra = (instruction >> 12u) & 0xFu;
    const unsigned rs = (instruction >> 8u) & 0xFu;
    const unsigned rm = instruction & 0xFu;
    if (rd == kPc || ra == kPc || rs == kPc || rm == kPc) {
      undefinedInstruction();
      return;
    }
    const int64_t product =
        int64_t{signedHalf(state_.reg(rm), (instruction & 0x20u) != 0u)} *
        signedHalf(state_.reg(rs), (instruction & 0x40u) != 0u);
    const int64_t result =
        product + static_cast<int32_t>(state_.reg(ra));
    state_.setReg(rd, static_cast<uint32_t>(result));
    if (result > 0x7FFFFFFFLL || result < -0x80000000LL)
      state_.setCpsr(state_.cpsr() | (1u << 27u));
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // SMLALxy: signed 16x16 plus a 64-bit accumulator, no flags.
  if ((instruction & 0x0FF00090u) == 0x01400080u) {
    const unsigned rdHi = (instruction >> 16u) & 0xFu;
    const unsigned rdLo = (instruction >> 12u) & 0xFu;
    const unsigned rs = (instruction >> 8u) & 0xFu;
    const unsigned rm = instruction & 0xFu;
    if (rdHi == kPc || rdLo == kPc || rdHi == rdLo ||
        rs == kPc || rm == kPc) {
      undefinedInstruction();
      return;
    }
    const int64_t product =
        int64_t{signedHalf(state_.reg(rm), (instruction & 0x20u) != 0u)} *
        signedHalf(state_.reg(rs), (instruction & 0x40u) != 0u);
    const uint64_t accumulator =
        (uint64_t{state_.reg(rdHi)} << 32u) | state_.reg(rdLo);
    const uint64_t result = accumulator + static_cast<uint64_t>(product);
    state_.setReg(rdLo, static_cast<uint32_t>(result));
    state_.setReg(rdHi, static_cast<uint32_t>(result >> 32u));
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // SMULWy/SMLAWy multiply a signed word by one signed halfword and use
  // the upper 32 bits of the signed 48-bit product.
  const bool smulw = (instruction & 0x0FF0F0B0u) == 0x012000A0u;
  const bool smlaw = (instruction & 0x0FF000B0u) == 0x01200080u;
  if (smulw || smlaw) {
    const unsigned rd = (instruction >> 16u) & 0xFu;
    const unsigned ra = (instruction >> 12u) & 0xFu;
    const unsigned rs = (instruction >> 8u) & 0xFu;
    const unsigned rm = instruction & 0xFu;
    if (rd == kPc || rs == kPc || rm == kPc ||
        (smlaw && ra == kPc) || (smulw && ra != 0u)) {
      undefinedInstruction();
      return;
    }
    const int64_t product =
        int64_t{static_cast<int32_t>(state_.reg(rm))} *
        signedHalf(state_.reg(rs), (instruction & 0x40u) != 0u);
    const int32_t upper = static_cast<int32_t>(
        static_cast<uint32_t>(static_cast<uint64_t>(product) >> 16u));
    const int64_t result = static_cast<int64_t>(upper) +
        (smlaw ? static_cast<int64_t>(
            static_cast<int32_t>(state_.reg(ra))) : 0LL);
    state_.setReg(rd, static_cast<uint32_t>(result));
    if (smlaw && (result > 0x7FFFFFFFLL || result < -0x80000000LL))
      state_.setCpsr(state_.cpsr() | (1u << 27u));
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // Long multiply: UMULL/UMLAL/SMULL/SMLAL.
  if ((instruction & 0x0F8000F0u) == 0x00800090u) {
    const bool signedMultiply = (instruction & (1u << 22u)) != 0u;
    const bool accumulate = (instruction & (1u << 21u)) != 0u;
    const bool setFlags = (instruction & (1u << 20u)) != 0u;
    const unsigned rdHi = (instruction >> 16u) & 0xFu;
    const unsigned rdLo = (instruction >> 12u) & 0xFu;
    const unsigned rs = (instruction >> 8u) & 0xFu;
    const unsigned rm = instruction & 0xFu;
    if (rdHi == rdLo || rdHi == kPc || rdLo == kPc ||
        rs == kPc || rm == kPc) {
      undefinedInstruction();
      return;
    }

    uint64_t product = 0u;
    if (signedMultiply) {
      const int64_t lhs = static_cast<int64_t>(
          static_cast<int32_t>(state_.reg(rm)));
      const int64_t rhs = static_cast<int64_t>(
          static_cast<int32_t>(state_.reg(rs)));
      product = static_cast<uint64_t>(lhs * rhs);
    } else {
      product = uint64_t{state_.reg(rm)} * state_.reg(rs);
    }
    if (accumulate) {
      const uint64_t accumulator =
          (uint64_t{state_.reg(rdHi)} << 32u) | state_.reg(rdLo);
      product += accumulator;
    }
    state_.setReg(rdLo, static_cast<uint32_t>(product));
    state_.setReg(rdHi, static_cast<uint32_t>(product >> 32u));
    if (setFlags) {
      uint32_t cpsr = state_.cpsr() & ~(kN | kZ);
      if ((product >> 63u) != 0u) cpsr |= kN;
      if (product == 0u) cpsr |= kZ;
      state_.setCpsr(cpsr);
    }
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // MUL/MLA: 32-bit product, optionally accumulated into Rd.
  if ((instruction & 0x0FC000F0u) == 0x00000090u) {
    const bool accumulate = (instruction & (1u << 21u)) != 0u;
    const bool setFlags = (instruction & (1u << 20u)) != 0u;
    const unsigned rd = (instruction >> 16u) & 0xFu;
    const unsigned rn = (instruction >> 12u) & 0xFu;
    const unsigned rs = (instruction >> 8u) & 0xFu;
    const unsigned rm = instruction & 0xFu;
    if (rd == kPc || rs == kPc || rm == kPc ||
        (accumulate && rn == kPc) || (!accumulate && rn != 0u) ||
        rd == rm) {
      undefinedInstruction();
      return;
    }
    uint32_t result = state_.reg(rm) * state_.reg(rs);
    if (accumulate) result += state_.reg(rn);
    state_.setReg(rd, result);
    if (setFlags) {
      uint32_t cpsr = state_.cpsr() & ~(kN | kZ);
      if ((result & kN) != 0u) cpsr |= kN;
      if (result == 0u) cpsr |= kZ;
      state_.setCpsr(cpsr);
    }
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // CLZ is part of the ARMv5TE instruction set implemented by ARM946E-S.
  if ((instruction & 0x0FFF0FF0u) == 0x016F0F10u) {
    const unsigned rd = (instruction >> 12u) & 0xFu;
    const unsigned rm = instruction & 0xFu;
    if (rd == kPc || rm == kPc) {
      undefinedInstruction();
      return;
    }
    state_.setReg(rd, static_cast<uint32_t>(std::countl_zero(state_.reg(rm))));
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // SWP/SWPB perform an indivisible read-then-write exchange on the data bus.
  // Word transfers use the aligned word lane; byte transfers preserve the
  // selected byte lane and do not alter neighbouring bytes.
  if ((instruction & 0x0FB00FF0u) == 0x01000090u) {
    const bool byteTransfer = (instruction & (1u << 22u)) != 0u;
    const unsigned rn = (instruction >> 16u) & 0xFu;
    const unsigned rd = (instruction >> 12u) & 0xFu;
    const unsigned rm = instruction & 0xFu;
    if (rn == kPc || rd == kPc || rm == kPc) {
      undefinedInstruction();
      return;
    }
    const uint32_t address = state_.reg(rn);
    const uint32_t source = state_.reg(rm);
    if (byteTransfer) {
      const uint8_t previous = read8_(address);
      write8_(address, static_cast<uint8_t>(source));
      state_.setReg(rd, previous);
    } else {
      const uint32_t aligned = address & ~3u;
      const uint32_t previous = read32_(aligned);
      write32_(aligned, source);
      state_.setReg(rd, std::rotr(previous,
                                  static_cast<int>((address & 3u) * 8u)));
    }
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // Block data transfers (LDM/STM), with ascending register/address order.
  if ((instruction & 0x0E000000u) == 0x08000000u) {
    const bool preIndexed = (instruction & (1u << 24u)) != 0u;
    const bool addOffset = (instruction & (1u << 23u)) != 0u;
    const bool userBank = (instruction & (1u << 22u)) != 0u;
    const bool writeback = (instruction & (1u << 21u)) != 0u;
    const bool load = (instruction & (1u << 20u)) != 0u;
    const unsigned rn = (instruction >> 16u) & 0xFu;
    const uint32_t registerList = instruction & 0xFFFFu;
    const unsigned count = std::popcount(registerList);

    const bool exceptionReturn =
        load && userBank && (registerList & (1u << kPc)) != 0u;
    if (count == 0u || rn == kPc ||
        (writeback && (registerList & (1u << rn)) != 0u)) {
      undefinedInstruction();
      return;
    }

    const uint32_t base = state_.reg(rn);
    const uint32_t byteCount = count * 4u;
    uint32_t address = 0u;
    if (addOffset)
      address = base + (preIndexed ? 4u : 0u);
    else
      address = base - byteCount + (preIndexed ? 0u : 4u);

    bool loadedPc = false;
    uint32_t loadedPcValue = 0u;
    if (load && (registerList & (1u << rn)) != 0u) {
      // ARM946E-S uses the base-restored Data Abort model. LDM may have
      // loaded Rn before a later transfer aborts; restore its pre-instruction
      // value in the step-level abort handler.
      pendingAbortBaseRestoreValid_ = true;
      pendingAbortBaseRestoreRegister_ = rn;
      pendingAbortBaseRestoreValue_ = base;
    }
    for (unsigned reg = 0; reg < 16u; ++reg) {
      if ((registerList & (1u << reg)) == 0u) continue;
      if (load) {
        const uint32_t value = read32_(address);
        if (reg == kPc) {
          loadedPcValue = value;
          loadedPc = true;
        } else if (userBank && !exceptionReturn) {
          // LDM^ without PC transfers the unbanked User register view.
          state_.setUserReg(reg, value);
        } else {
          state_.setReg(reg, value);
        }
      } else {
        // STM^ always stores the User register view (except the architectural
        // PC pipeline value), even when executing in a privileged mode.
        const uint32_t value = reg == kPc
            ? pc + 12u
            : (userBank ? state_.userReg(reg) : state_.reg(reg));
        write32_(address, value);
      }
      address += 4u;
    }

    const auto writeBackBase = [this, writeback, addOffset, base,
                                 byteCount, rn]() {
      if (!writeback) return;
      state_.setReg(rn, addOffset ? base + byteCount : base - byteCount);
    };
    if (exceptionReturn) {
      // LDM^ including PC is the architectural exception-return form:
      // restore CPSR from the current mode's SPSR before aligning the PC.
      writeBackBase();
      const uint32_t savedStatus = state_.spsr();
      if (!state_.setCpsr(savedStatus)) {
        undefinedInstruction();
        return;
      }
      state_.setReg(kPc, loadedPcValue &
          ((state_.cpsr() & kT) != 0u ? ~1u : ~3u));
      pipelineFlushed_ = true;
    } else if (loadedPc) {
      if (!loadWritePc(loadedPcValue)) return;
      writeBackBase();
    } else {
      writeBackBase();
      state_.setReg(kPc, sequentialPc);
    }
    pendingAbortBaseRestoreValid_ = false;
    return;
  }

  // ARMv5TE doubleword transfers (LDRD/STRD). The destination/source pair
  // is an even register followed by its odd successor.
  if ((instruction & 0x0E000090u) == 0x00000090u &&
      (instruction & (1u << 20u)) == 0u &&
      ((instruction >> 5u) & 3u) >= 2u) {
    const bool load = ((instruction >> 5u) & 3u) == 2u;
    const bool preIndexed = (instruction & (1u << 24u)) != 0u;
    const bool addOffset = (instruction & (1u << 23u)) != 0u;
    const bool immediateOffset = (instruction & (1u << 22u)) != 0u;
    const bool writeback = (instruction & (1u << 21u)) != 0u;
    const unsigned rn = (instruction >> 16u) & 0xFu;
    const unsigned rd = (instruction >> 12u) & 0xFu;
    if ((rd & 1u) != 0u || rd > 12u ||
        (!preIndexed && !writeback) ||
        (writeback && (rn == kPc || rn == rd || rn == rd + 1u))) {
      undefinedInstruction();
      return;
    }

    uint32_t offset = 0u;
    if (immediateOffset) {
      offset = ((instruction >> 4u) & 0xF0u) | (instruction & 0xFu);
    } else {
      if ((instruction & 0x00000F00u) != 0u) {
        undefinedInstruction();
        return;
      }
      const unsigned rm = instruction & 0xFu;
      if (rm == kPc) {
        undefinedInstruction();
        return;
      }
      offset = state_.reg(rm);
    }
    const uint32_t base = rn == kPc ? pc + 8u : state_.reg(rn);
    const uint32_t adjusted = addOffset ? base + offset : base - offset;
    const uint32_t address = preIndexed ? adjusted : base;
    if ((address & 7u) != 0u) {
      undefinedInstruction();
      return;
    }

    if (load) {
      const uint32_t low = read32_(address);
      const uint32_t high = read32_(address + 4u);
      state_.setReg(rd, low);
      state_.setReg(rd + 1u, high);
    } else {
      write32_(address, state_.reg(rd));
      write32_(address + 4u, state_.reg(rd + 1u));
    }
    if (writeback) state_.setReg(rn, adjusted);
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // Halfword and signed data transfers (LDRH/STRH/LDRSB/LDRSH).
  // ARMv5 uses the split imm4 high/low fields for immediate offsets.
  if ((instruction & 0x0E000090u) == 0x00000090u) {
    const bool preIndexed = (instruction & (1u << 24u)) != 0u;
    const bool addOffset = (instruction & (1u << 23u)) != 0u;
    const bool immediateOffset = (instruction & (1u << 22u)) != 0u;
    const bool writeback = (instruction & (1u << 21u)) != 0u || !preIndexed;
    const bool load = (instruction & (1u << 20u)) != 0u;
    const unsigned rn = (instruction >> 16u) & 0xFu;
    const unsigned rd = (instruction >> 12u) & 0xFu;
    const unsigned operation = (instruction >> 5u) & 3u;

    // Operation 00 is the multiply/extra-load encoding space, not a
    // halfword transfer. Signed stores and PC destinations are undefined.
    if (operation == 0u || (writeback && rn == kPc) ||
        (writeback && rn == rd) || rd == kPc ||
        (!load && operation != 1u)) {
      undefinedInstruction();
      return;
    }
    uint32_t offset = 0u;
    if (immediateOffset) {
      if ((instruction & (1u << 4u)) == 0u) {
        undefinedInstruction();
        return;
      }
      offset = ((instruction >> 4u) & 0xF0u) | (instruction & 0xFu);
    } else {
      if ((instruction & 0x00000F00u) != 0u) {
        undefinedInstruction();
        return;
      }
      const unsigned rm = instruction & 0xFu;
      offset = rm == kPc ? pc + 8u : state_.reg(rm);
    }

    const uint32_t base = rn == kPc ? pc + 8u : state_.reg(rn);
    const uint32_t adjusted = addOffset ? base + offset : base - offset;
    const uint32_t address = preIndexed ? adjusted : base;

    if (!load) {
      const uint32_t value = state_.reg(rd);
      storeHalf(address, static_cast<uint16_t>(value));
    } else {
      uint32_t value = 0u;
      if (operation == 1u) { // unsigned halfword
        const uint32_t aligned = address & ~1u;
        value = uint32_t{read8_(aligned)} |
                (uint32_t{read8_(aligned + 1u)} << 8u);
        if ((address & 1u) != 0u) value = std::rotr(value, 8);
      } else if (operation == 2u) { // signed byte
        const uint32_t byte = read8_(address);
        value = (byte ^ 0x80u) - 0x80u;
      } else { // signed halfword; odd addresses follow the ARM9 signed-byte rule
        if ((address & 1u) != 0u) {
          const uint32_t byte = read8_(address);
          value = (byte ^ 0x80u) - 0x80u;
        } else {
          const uint32_t half = uint32_t{read8_(address)} |
              (uint32_t{read8_(address + 1u)} << 8u);
          value = (half ^ 0x8000u) - 0x8000u;
        }
      }
      state_.setReg(rd, value);
    }

    if (writeback) state_.setReg(rn, adjusted);
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // Single data transfers: immediate or shifted-register offsets,
  // pre/post indexing, optional writeback, and word/unsigned-byte accesses.
  if ((instruction & 0x0C000000u) == 0x04000000u) {
    const bool registerOffset = (instruction & (1u << 25u)) != 0u;
    const bool preIndexed = (instruction & (1u << 24u)) != 0u;
    const bool addOffset = (instruction & (1u << 23u)) != 0u;
    const bool byteTransfer = (instruction & (1u << 22u)) != 0u;
    const bool writeback = (instruction & (1u << 21u)) != 0u || !preIndexed;
    const bool load = (instruction & (1u << 20u)) != 0u;
    const unsigned rn = (instruction >> 16u) & 0xFu;
    const unsigned rd = (instruction >> 12u) & 0xFu;

    const bool unprivilegedTransfer =
        !preIndexed && (instruction & (1u << 21u)) != 0u;
    if ((writeback && rn == kPc) || (writeback && rn == rd) ||
        (byteTransfer && rd == kPc) ||
        (unprivilegedTransfer && rd == kPc)) {
      undefinedInstruction();
      return;
    }

    const uint32_t base = rn == kPc ? pc + 8u : state_.reg(rn);
    uint32_t offset = instruction & 0xFFFu;
    if (registerOffset) {
      if ((instruction & (1u << 4u)) != 0u) {
        undefinedInstruction();
        return;
      }
      const uint32_t shiftedInstruction = instruction & ~(1u << 25u);
      offset = operand2(shiftedInstruction).value;
    }
    const uint32_t adjusted = addOffset ? base + offset : base - offset;
    const uint32_t address = preIndexed ? adjusted : base;

    struct UserAccessScope {
      bool& flag;
      bool previous;
      UserAccessScope(bool& value, bool forceUser)
          : flag(value), previous(value) {
        if (forceUser) flag = true;
      }
      ~UserAccessScope() { flag = previous; }
    } userAccessScope(forceUserAccess_, unprivilegedTransfer);

    if (load) {
      uint32_t value = 0;
      if (byteTransfer) {
        value = read8_(address);
      } else {
        const uint32_t aligned = address & ~3u;
        value = std::rotr(read32_(aligned),
                          static_cast<int>((address & 3u) * 8u));
      }
      if (rd == kPc) {
        if (!loadWritePc(value)) return;
      } else {
        state_.setReg(rd, value);
      }
    } else {
      const uint32_t value = rd == kPc ? pc + 12u : state_.reg(rd);
      if (byteTransfer) write8_(address, static_cast<uint8_t>(value));
      else write32_(address & ~3u, value);
    }

    if (writeback) state_.setReg(rn, adjusted);
    if (!pipelineFlushed_) state_.setReg(kPc, sequentialPc);
    return;
  }

  // Privileged CP15 MRC/MCR transfers. Unsupported or unprivileged
  // coprocessor transfers are taken as Undefined Instruction.
  if ((instruction & 0x0F000010u) == 0x0E000010u &&
      ((instruction >> 8u) & 0xFu) == 0xFu) {
    if (cp15_ == nullptr) { undefinedInstruction(); return; }
    std::array<uint32_t, 16> registers{};
    for (unsigned i = 0; i < registers.size(); ++i)
      registers[i] = state_.reg(i);
    uint32_t cpsr = state_.cpsr();
    const bool privileged = (state_.mode() != NDSARM9State::Mode::User && !forceUserAccess_);
    if (!cp15_->executeTransfer(instruction, registers, cpsr, privileged)) {
      undefinedInstruction();
      return;
    }
    for (unsigned i = 0; i < 15u; ++i) state_.setReg(i, registers[i]);
    if (!state_.setCpsr(cpsr))
      throw std::logic_error("CP15 transfer produced an invalid ARM9 CPSR");
    state_.setReg(kPc, sequentialPc);
    return;
  }

  // ARM data-processing instructions (logical, arithmetic, compare and test).
  if ((instruction & 0x0C000000u) == 0u &&
      ((instruction & (1u << 25u)) != 0u ||
       (instruction & 0x00000090u) != 0x00000090u)) {
    const unsigned opcode = (instruction >> 21u) & 0xFu;
    const bool setFlags = (instruction & (1u << 20u)) != 0u;
    const unsigned rn = (instruction >> 16u) & 0xFu;
    const unsigned rd = (instruction >> 12u) & 0xFu;
    const uint32_t lhs = rn == kPc ? pc + 8u : state_.reg(rn);
    if ((instruction & (1u << 4u)) != 0u &&
        ((instruction >> 8u) & 0xFu) == kPc) {
      undefinedInstruction();
      return;
    }
    const ShifterResult shifted = operand2(instruction);
    const uint32_t rhs = shifted.value;
    uint32_t result = 0;
    bool carry = shifted.carry;
    bool overflow = (state_.cpsr() & kV) != 0u;
    bool arithmetic = false;
    bool writesResult = true;

    switch (opcode) {
      case 0x0: result = lhs & rhs; break; // AND
      case 0x1: result = lhs ^ rhs; break; // EOR
      case 0x2: { // SUB
        const uint64_t wide = uint64_t{lhs} + uint64_t{~rhs} + 1u;
        result = static_cast<uint32_t>(wide);
        carry = (wide >> 32u) != 0u;
        overflow = ((lhs ^ rhs) & (lhs ^ result) & kN) != 0u;
        arithmetic = true; break;
      }
      case 0x3: { // RSB
        const uint64_t wide = uint64_t{rhs} + uint64_t{~lhs} + 1u;
        result = static_cast<uint32_t>(wide);
        carry = (wide >> 32u) != 0u;
        overflow = ((rhs ^ lhs) & (rhs ^ result) & kN) != 0u;
        arithmetic = true; break;
      }
      case 0x4: { // ADD
        const uint64_t wide = uint64_t{lhs} + rhs;
        result = static_cast<uint32_t>(wide);
        carry = (wide >> 32u) != 0u;
        overflow = ((~(lhs ^ rhs)) & (lhs ^ result) & kN) != 0u;
        arithmetic = true; break;
      }
      case 0x5: { // ADC
        const uint32_t cin = (state_.cpsr() & kC) != 0u ? 1u : 0u;
        const uint64_t wide = uint64_t{lhs} + rhs + cin;
        result = static_cast<uint32_t>(wide);
        carry = (wide >> 32u) != 0u;
        overflow = ((~(lhs ^ rhs)) & (lhs ^ result) & kN) != 0u;
        arithmetic = true; break;
      }
      case 0x6: { // SBC
        const uint32_t borrow = (state_.cpsr() & kC) != 0u ? 0u : 1u;
        const uint64_t wide = uint64_t{lhs} + uint64_t{~rhs} + (1u - borrow);
        result = static_cast<uint32_t>(wide);
        carry = (wide >> 32u) != 0u;
        overflow = ((lhs ^ rhs) & (lhs ^ result) & kN) != 0u;
        arithmetic = true; break;
      }
      case 0x7: { // RSC
        const uint32_t borrow = (state_.cpsr() & kC) != 0u ? 0u : 1u;
        const uint64_t wide = uint64_t{rhs} + uint64_t{~lhs} + (1u - borrow);
        result = static_cast<uint32_t>(wide);
        carry = (wide >> 32u) != 0u;
        overflow = ((rhs ^ lhs) & (rhs ^ result) & kN) != 0u;
        arithmetic = true; break;
      }
      case 0x8: result = lhs & rhs; writesResult = false; break; // TST
      case 0x9: result = lhs ^ rhs; writesResult = false; break; // TEQ
      case 0xA: { // CMP
        const uint64_t wide = uint64_t{lhs} + uint64_t{~rhs} + 1u;
        result = static_cast<uint32_t>(wide);
        carry = (wide >> 32u) != 0u;
        overflow = ((lhs ^ rhs) & (lhs ^ result) & kN) != 0u;
        arithmetic = true; writesResult = false; break;
      }
      case 0xB: { // CMN
        const uint64_t wide = uint64_t{lhs} + rhs;
        result = static_cast<uint32_t>(wide);
        carry = (wide >> 32u) != 0u;
        overflow = ((~(lhs ^ rhs)) & (lhs ^ result) & kN) != 0u;
        arithmetic = true; writesResult = false; break;
      }
      case 0xC: result = lhs | rhs; break; // ORR
      case 0xD: result = rhs; break; // MOV
      case 0xE: result = lhs & ~rhs; break; // BIC
      case 0xF: result = ~rhs; break; // MVN
      default: undefinedInstruction(); return;
    }
    if (!writesResult && !setFlags) { undefinedInstruction(); return; }
    if (writesResult) writeResult(rd, result, setFlags, carry, overflow, arithmetic);
    else {
      uint32_t cpsr = state_.cpsr() & ~(kN | kZ | kC);
      if ((result & kN) != 0u) cpsr |= kN;
      if (result == 0u) cpsr |= kZ;
      if (carry) cpsr |= kC;
      if (arithmetic) {
        if (overflow) cpsr |= kV;
        else cpsr &= ~kV;
      }
      state_.setCpsr(cpsr);
    }
    if (!pipelineFlushed_) state_.setReg(kPc, sequentialPc);
    return;
  }

  if ((instruction & 0x0F000000u) == 0x0F000000u) {
    softwareInterrupt((instruction >> 16u) & 0xFFu, sequentialPc);
    return;
  }

  // Any instruction class not implemented by this execution slice traps.
  undefinedInstruction();
}

#include "emulators/cpu/M68000/M68000.hh"

#include <utility>

namespace {

constexpr uint32_t kMask[3] = {0xFFu, 0xFFFFu, 0xFFFFFFFFu};
constexpr uint32_t kMsb[3] = {0x80u, 0x8000u, 0x80000000u};

constexpr uint16_t kC = 0x01, kV = 0x02, kZ = 0x04, kN = 0x08, kX = 0x10;

/// Extra clock cycles of each effective address kind {byte/word, long}.
/// Kinds: 0 Dn, 1 An, 2 (An), 3 (An)+, 4 -(An), 5 d16(An), 6 d8(An,Xn),
/// 7 abs.W, 8 abs.L, 9 d16(PC), 10 d8(PC,Xn), 11 #imm.
constexpr uint32_t kEaCost[12][2] = {{0, 0},   {0, 0},  {4, 8},   {4, 8},
                                     {6, 10},  {8, 12}, {10, 14}, {8, 12},
                                     {12, 16}, {8, 12}, {10, 14}, {4, 8}};

// Allowed effective address kinds, as bit masks over the kinds above.
constexpr uint32_t kAll = 0xFFF;
constexpr uint32_t kData = 0xFFD;       // everything but An
constexpr uint32_t kMemory = 0x1FC;     // kinds 2-8
constexpr uint32_t kAlterable = 0x1FD;  // Dn + kinds 2-8
constexpr uint32_t kControl = 0x7E4;    // 2, 5-10
constexpr uint32_t kCtlAlt = 0x1E4;     // 2, 5-8

inline uint32_t sext(uint32_t v, int sz) {
  if (sz == 0) {
    return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(v)));
  }
  if (sz == 1) {
    return static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(v)));
  }
  return v;
}

inline int eaKind(int mode, int reg) {
  if (mode < 7) return mode;
  return reg <= 4 ? 7 + reg : -1;
}

/// Operand size field of the usual 2-bit encoding (0 byte, 1 word, 2 long).
inline int sizeField(unsigned bits) {
  return bits == 3 ? -1 : static_cast<int>(bits);
}

}  // namespace

// ---------------------------------------------------------------------------
// Memory
// ---------------------------------------------------------------------------

uint32_t M68000::rd(uint32_t addr, int sz) {
  const uint32_t full = addr;
  addr &= 0xFFFFFF;
  if (sz == 0) return bus_->readByte(addr);
  if ((addr & 1U) != 0) {
    if (!faulted_) {
      faulted_ = true;
      faultAddr_ = full;
      faultWrite_ = false;
      faultFetch_ = false;
    }
    return 0;
  }
  if (sz == 1) return bus_->readWord(addr);
  const uint32_t hi = bus_->readWord(addr);
  const uint32_t lo = bus_->readWord((addr + 2) & 0xFFFFFF);
  return (hi << 16) | lo;
}

void M68000::wr(uint32_t addr, int sz, uint32_t v) {
  const uint32_t full = addr;
  addr &= 0xFFFFFF;
  if (faulted_) return;
  if (sz == 0) {
    bus_->writeByte(addr, static_cast<uint8_t>(v));
    return;
  }
  if ((addr & 1U) != 0) {
    faulted_ = true;
    faultAddr_ = full;
    faultWrite_ = true;
    faultFetch_ = false;
    return;
  }
  if (sz == 1) {
    bus_->writeWord(addr, static_cast<uint16_t>(v));
    return;
  }
  bus_->writeWord(addr, static_cast<uint16_t>(v >> 16));
  bus_->writeWord((addr + 2) & 0xFFFFFF, static_cast<uint16_t>(v));
}

uint16_t M68000::fetch() {
  const uint16_t w = bus_->readWord(pc_ & 0xFFFFFE);
  pc_ += 2;
  return w;
}

void M68000::push16(uint16_t v) {
  a_[7] -= 2;
  wr(a_[7], 1, v);
}

void M68000::push32(uint32_t v) {
  a_[7] -= 4;
  wr(a_[7], 2, v);
}

uint16_t M68000::pop16() {
  const uint16_t v = static_cast<uint16_t>(rd(a_[7], 1));
  a_[7] += 2;
  return v;
}

uint32_t M68000::pop32() {
  const uint32_t v = rd(a_[7], 2);
  a_[7] += 4;
  return v;
}

// ---------------------------------------------------------------------------
// Status register and flags
// ---------------------------------------------------------------------------

void M68000::setSR(uint16_t v) {
  v &= 0xA71F;
  const bool wasS = supervisor();
  const bool nowS = (v & 0x2000) != 0;
  if (wasS != nowS) {
    if (wasS) {
      ssp_ = a_[7];
      a_[7] = usp_;
    } else {
      usp_ = a_[7];
      a_[7] = ssp_;
    }
  }
  sr_ = v;
}

bool M68000::cond(int c) const {
  const bool cf = (sr_ & kC) != 0, vf = (sr_ & kV) != 0;
  const bool zf = (sr_ & kZ) != 0, nf = (sr_ & kN) != 0;
  switch (c & 15) {
    case 0:
      return true;
    case 1:
      return false;
    case 2:
      return !cf && !zf;
    case 3:
      return cf || zf;
    case 4:
      return !cf;
    case 5:
      return cf;
    case 6:
      return !zf;
    case 7:
      return zf;
    case 8:
      return !vf;
    case 9:
      return vf;
    case 10:
      return !nf;
    case 11:
      return nf;
    case 12:
      return nf == vf;
    case 13:
      return nf != vf;
    case 14:
      return !zf && nf == vf;
    default:
      return zf || nf != vf;
  }
}

void M68000::setNZ(uint32_t r, int sz) {
  sr_ = static_cast<uint16_t>(sr_ & ~(kN | kZ));
  if ((r & kMask[sz]) == 0) sr_ |= kZ;
  if ((r & kMsb[sz]) != 0) sr_ |= kN;
}

uint32_t M68000::doLogic(uint32_t r, int sz) {
  r &= kMask[sz];
  setNZ(r, sz);
  sr_ = static_cast<uint16_t>(sr_ & ~(kV | kC));
  return r;
}

uint32_t M68000::doAdd(uint32_t s, uint32_t d, int sz, bool useX, bool setX) {
  const uint32_t m = kMask[sz];
  const uint64_t x = (useX && (sr_ & kX) != 0) ? 1 : 0;
  const uint64_t full = static_cast<uint64_t>(s & m) + (d & m) + x;
  const uint32_t res = static_cast<uint32_t>(full) & m;
  const bool c = full > m;
  const bool v = ((~(s ^ d)) & (s ^ res) & kMsb[sz]) != 0;
  const bool z = (sr_ & kZ) != 0;
  sr_ = static_cast<uint16_t>(sr_ & ~(kN | kZ | kV | kC));
  if (c) sr_ |= kC;
  if (v) sr_ |= kV;
  if ((res & kMsb[sz]) != 0) sr_ |= kN;
  if (useX ? (res == 0 && z) : res == 0) sr_ |= kZ;
  if (setX) sr_ = static_cast<uint16_t>(c ? (sr_ | kX) : (sr_ & ~kX));
  return res;
}

uint32_t M68000::doSub(uint32_t s, uint32_t d, int sz, bool useX, bool setX,
                       bool keepZ) {
  const uint32_t m = kMask[sz];
  const uint64_t x = (useX && (sr_ & kX) != 0) ? 1 : 0;
  const uint32_t res =
      static_cast<uint32_t>(static_cast<uint64_t>(d & m) - (s & m) - x) & m;
  const bool c = static_cast<uint64_t>(s & m) + x > (d & m);
  const bool v = (((s ^ d) & (d ^ res)) & kMsb[sz]) != 0;
  const bool z = (sr_ & kZ) != 0;
  sr_ = static_cast<uint16_t>(sr_ & ~(kN | kZ | kV | kC));
  if (c) sr_ |= kC;
  if (v) sr_ |= kV;
  if ((res & kMsb[sz]) != 0) sr_ |= kN;
  if (keepZ ? (res == 0 && z) : res == 0) sr_ |= kZ;
  if (setX) sr_ = static_cast<uint16_t>(c ? (sr_ | kX) : (sr_ & ~kX));
  return res;
}

// ---------------------------------------------------------------------------
// Effective addresses
// ---------------------------------------------------------------------------

bool M68000::eaValid(int mode, int reg, uint32_t allowed) const {
  const int k = eaKind(mode, reg);
  return k >= 0 && ((allowed >> k) & 1U) != 0;
}

uint32_t M68000::eaCost(int mode, int reg, int sz) const {
  const int k = eaKind(mode, reg);
  return k < 0 ? 0 : kEaCost[k][sz == 2 ? 1 : 0];
}

M68000::Ea M68000::ea(int mode, int reg, int sz) {
  Ea e;
  e.reg = reg;
  const int k = eaKind(mode, reg);
  cycles_ += kEaCost[k < 0 ? 0 : k][sz == 2 ? 1 : 0];
  const uint32_t step = sz == 0 ? (reg == 7 ? 2U : 1U) : (sz == 1 ? 2U : 4U);
  auto index = [this](uint16_t ext) {
    uint32_t xn =
        (ext & 0x8000) != 0 ? a_[(ext >> 12) & 7] : d_[(ext >> 12) & 7];
    if ((ext & 0x0800) == 0) xn = sext(xn, 1);
    return xn + sext(ext & 0xFF, 0);
  };
  switch (k) {
    case 0:
      e.kind = 0;
      break;
    case 1:
      e.kind = 1;
      break;
    case 2:
      e.kind = 2;
      e.addr = a_[reg];
      break;
    case 3:
      e.kind = 2;
      e.addr = a_[reg];
      a_[reg] += step;
      break;
    case 4:
      e.kind = 2;
      a_[reg] -= step;
      e.addr = a_[reg];
      break;
    case 5:
      e.kind = 2;
      e.addr = a_[reg] + sext(fetch(), 1);
      break;
    case 6: {
      e.kind = 2;
      const uint16_t ext = fetch();
      e.addr = a_[reg] + index(ext);
      break;
    }
    case 7:
      e.kind = 2;
      e.addr = sext(fetch(), 1);
      break;
    case 8: {
      e.kind = 2;
      const uint32_t hi = fetch();
      e.addr = (hi << 16) | fetch();
      break;
    }
    case 9: {
      e.kind = 2;
      const uint32_t base = pc_;
      e.addr = base + sext(fetch(), 1);
      break;
    }
    case 10: {
      e.kind = 2;
      const uint32_t base = pc_;
      const uint16_t ext = fetch();
      e.addr = base + index(ext);
      break;
    }
    case 11:
      e.kind = 3;
      if (sz == 2) {
        const uint32_t hi = fetch();
        e.val = (hi << 16) | fetch();
      } else {
        e.val = fetch() & kMask[sz];
      }
      break;
    default:
      break;
  }
  return e;
}

uint32_t M68000::eaRead(const Ea &e, int sz) {
  switch (e.kind) {
    case 0:
      return d_[e.reg] & kMask[sz];
    case 1:
      return a_[e.reg] & kMask[sz];
    case 2:
      return rd(e.addr, sz);
    default:
      return e.val;
  }
}

void M68000::eaWrite(const Ea &e, int sz, uint32_t v) {
  switch (e.kind) {
    case 0:
      d_[e.reg] = (d_[e.reg] & ~kMask[sz]) | (v & kMask[sz]);
      break;
    case 1:
      a_[e.reg] = v;
      break;
    case 2:
      wr(e.addr, sz, v);
      break;
    default:
      break;
  }
}

// ---------------------------------------------------------------------------
// Exceptions
// ---------------------------------------------------------------------------

void M68000::exception(int vector, uint32_t stackedPc, uint32_t cost) {
  const uint16_t old = sr_;
  setSR(static_cast<uint16_t>((sr_ | 0x2000) & 0x7FFF));
  push32(stackedPc);
  push16(old);
  pc_ = rd(static_cast<uint32_t>(vector) * 4, 2);
  cycles_ += cost;
}

void M68000::addressError() {
  const uint16_t old = sr_;
  const uint16_t ir = static_cast<uint16_t>(bus_->readWord(ppc_ & 0xFFFFFE));
  setSR(static_cast<uint16_t>((sr_ | 0x2000) & 0x7FFF));
  faulted_ = false;
  const uint16_t fc = static_cast<uint16_t>(((old & 0x2000) != 0 ? 4 : 0) |
                                            (faultFetch_ ? 2 : 1));
  push32(faultFetch_ ? pc_ : pc_ + 2);
  push16(old);
  push16(ir);
  push32(faultAddr_);
  push16(static_cast<uint16_t>((ir & 0xFFE0) | fc | (faultWrite_ ? 0 : 0x10)));
  pc_ = rd(3 * 4, 2);
  cycles_ += 50;
}

void M68000::illegal() { exception(4, ppc_, 34); }
void M68000::privilege() { exception(8, ppc_, 34); }

// ---------------------------------------------------------------------------
// Control
// ---------------------------------------------------------------------------

void M68000::reset() {
  d_.fill(0);
  a_.fill(0);
  usp_ = 0;
  sr_ = 0x2700;
  stopped_ = false;
  halted_ = false;
  irqLevel_ = 0;
  lastIrq_ = 0;
  faulted_ = false;
  a_[7] = rd(0, 2);
  ssp_ = a_[7];
  pc_ = rd(4, 2);
}

M68000State M68000::getState() const {
  M68000State s;
  s.d = d_;
  s.a = a_;
  s.pc = pc_;
  s.sr = sr_;
  s.stopped = stopped_;
  s.halted = halted_;
  s.irqLevel = irqLevel_;
  if ((sr_ & 0x2000) != 0) {
    s.ssp = a_[7];
    s.usp = usp_;
  } else {
    s.usp = a_[7];
    s.ssp = ssp_;
  }
  return s;
}

void M68000::setState(const M68000State &s) {
  d_ = s.d;
  a_ = s.a;
  pc_ = s.pc;
  sr_ = s.sr & 0xA71F;
  usp_ = s.usp;
  ssp_ = s.ssp;
  a_[7] = (sr_ & 0x2000) != 0 ? ssp_ : usp_;
  stopped_ = s.stopped;
  halted_ = s.halted;
  irqLevel_ = s.irqLevel & 7;
  lastIrq_ = irqLevel_;
  faulted_ = false;
}

uint32_t M68000::execute() {
  if (halted_) return 4;
  cycles_ = 0;
  faulted_ = false;
  const int level = irqLevel_;
  const int mask = (sr_ >> 8) & 7;
  const bool take = level > mask || (level == 7 && lastIrq_ != 7);
  lastIrq_ = level;
  if (take && level > 0) {
    stopped_ = false;
    const uint16_t old = sr_;
    setSR(static_cast<uint16_t>(((sr_ | 0x2000) & 0x78FF) | (level << 8)));
    push32(pc_);
    push16(old);
    pc_ = rd(static_cast<uint32_t>(24 + level) * 4, 2);
    return 44;
  }
  if (stopped_) return 4;

  ppc_ = pc_;
  if ((pc_ & 1U) != 0) {
    faulted_ = true;
    faultAddr_ = pc_;
    faultWrite_ = false;
    faultFetch_ = true;
    addressError();
    return cycles_;
  }
  const uint16_t op = fetch();
  switch (op >> 12) {
    case 0x0:
      group0(op);
      break;
    case 0x1:
    case 0x2:
    case 0x3:
      move(op);
      break;
    case 0x4:
      group4(op);
      break;
    case 0x5:
      group5(op);
      break;
    case 0x6:
      group6(op);
      break;
    case 0x7:
      d_[(op >> 9) & 7] = sext(op & 0xFF, 0);
      doLogic(d_[(op >> 9) & 7], 2);
      cycles_ += 4;
      break;
    case 0x8:
      group8(op);
      break;
    case 0x9:
      groupAddSub(op, false);
      break;
    case 0xA:
      exception(10, ppc_, 34);
      break;
    case 0xB:
      groupB(op);
      break;
    case 0xC:
      groupC(op);
      break;
    case 0xD:
      groupAddSub(op, true);
      break;
    case 0xE:
      groupE(op);
      break;
    default:
      exception(11, ppc_, 34);
      break;
  }
  if (faulted_) addressError();
  return cycles_;
}

// ---------------------------------------------------------------------------
// BCD
// ---------------------------------------------------------------------------

uint8_t M68000::bcd(int kind, uint32_t s, uint32_t d) {
  // Formulas fitted to hardware-derived results, including the behaviour on
  // invalid BCD digits (see the SingleStepTests ABCD/SBCD/NBCD suites).
  const int x = (sr_ & kX) != 0 ? 1 : 0;
  int tmp, res;
  bool c;
  if (kind == 0) {  // ABCD
    const int src = static_cast<int>(s & 0xFF),
              dst = static_cast<int>(d & 0xFF);
    int low = (src & 0xF) + (dst & 0xF) + x;
    if (low > 9) low += 6;
    int hi = (src >> 4) + (dst >> 4) + (low >> 4);
    c = hi > 9;
    if (c) hi += 6;
    res = ((hi << 4) | (low & 0xF)) & 0xFF;
    tmp = src + dst + x;
  } else {  // SBCD (kind 1) and NBCD (kind 2: the minuend is 0)
    const int minuend = kind == 1 ? static_cast<int>(d & 0xFF) : 0;
    const int sub =
        kind == 1 ? static_cast<int>(s & 0xFF) : static_cast<int>(d & 0xFF);
    tmp = minuend - sub - x;
    const int corf = (minuend & 0xF) - (sub & 0xF) - x < 0 ? 6 : 0;
    c = tmp - corf < 0;
    res = (tmp - corf - (tmp < 0 ? 0x60 : 0)) & 0xFF;
  }
  const bool v = (kind == 0 ? (~tmp & res) : (tmp & ~res)) & 0x80;
  uint16_t sr = static_cast<uint16_t>(sr_ & ~(kN | kV | kC | kX));
  if (res != 0) sr = static_cast<uint16_t>(sr & ~kZ);
  if ((res & 0x80) != 0) sr |= kN;
  if (v) sr |= kV;
  if (c) sr |= static_cast<uint16_t>(kC | kX);
  sr_ = sr;
  return static_cast<uint8_t>(res);
}

// ---------------------------------------------------------------------------
// Shifts
// ---------------------------------------------------------------------------

uint32_t M68000::shift(int type, uint32_t v, int count, int sz) {
  const uint32_t m = kMask[sz], msb = kMsb[sz];
  const bool left = (type & 4) != 0;
  const int t = type & 3;
  v &= m;
  bool x = (sr_ & kX) != 0;
  bool c = count == 0 && t == 2 ? x : false;
  bool vf = false;
  for (int i = 0; i < count; ++i) {
    if (left) {
      const bool out = (v & msb) != 0;
      uint32_t nv = (v << 1) & m;
      if (t == 2) nv |= x ? 1U : 0U;
      if (t == 3) nv |= out ? 1U : 0U;
      if (t == 0 && ((v ^ nv) & msb) != 0) vf = true;
      v = nv;
      c = out;
      if (t != 3) x = out;
    } else {
      const bool out = (v & 1U) != 0;
      uint32_t nv = v >> 1;
      if (t == 0) nv |= v & msb;
      if (t == 2) nv |= x ? msb : 0U;
      if (t == 3) nv |= out ? msb : 0U;
      v = nv;
      c = out;
      if (t != 3) x = out;
    }
  }
  sr_ = static_cast<uint16_t>(sr_ & ~(kN | kZ | kV | kC));
  if (count > 0 && t != 3)
    sr_ = static_cast<uint16_t>(x ? (sr_ | kX) : (sr_ & ~kX));
  if (c) sr_ |= kC;
  if (vf) sr_ |= kV;
  setNZ(v, sz);
  return v;
}

// ---------------------------------------------------------------------------
// Group 0: immediate operations and bit manipulation
// ---------------------------------------------------------------------------

void M68000::bitOp(uint16_t op, bool immediate) {
  const int mode = (op >> 3) & 7, reg = op & 7;
  const int type = (op >> 6) & 3;
  uint32_t n = 0;
  if (immediate)
    n = fetch() & 0xFF;
  else
    n = d_[(op >> 9) & 7];
  const uint32_t allowed =
      type == 0 ? (immediate ? (kData & ~(1U << 11)) : kData) : kAlterable;
  if (!eaValid(mode, reg, allowed)) {
    illegal();
    return;
  }
  const bool isReg = mode == 0;
  const int bit = static_cast<int>(isReg ? (n & 31) : (n & 7));
  const Ea e = ea(mode, reg, isReg ? 2 : 0);
  uint32_t v = isReg ? d_[reg] : eaRead(e, 0);
  const uint32_t mask = 1U << bit;
  sr_ = static_cast<uint16_t>((v & mask) != 0 ? (sr_ & ~kZ) : (sr_ | kZ));
  const bool hi = bit > 15;
  if (type == 0) {
    cycles_ += isReg ? (immediate ? 10 : 6) : (immediate ? 8 : 4);
    if (!immediate && eaKind(mode, reg) == 11) cycles_ += 2;
    return;
  }
  if (type == 1)
    v ^= mask;
  else if (type == 2)
    v &= ~mask;
  else
    v |= mask;
  if (isReg) {
    d_[reg] = v;
    const uint32_t base = type == 2 ? 8 : 6;
    cycles_ += base + (immediate ? 4 : 0) + (hi ? 2 : 0);
  } else {
    wr(e.addr, 0, v);
    cycles_ += immediate ? 12 : 8;
  }
}

void M68000::group0(uint16_t op) {
  const int mode = (op >> 3) & 7, reg = op & 7;
  if ((op & 0x0100) != 0) {
    if (mode == 1) {  // MOVEP
      const bool toMem = (op & 0x80) != 0;
      const bool isLong = (op & 0x40) != 0;
      const int dr = (op >> 9) & 7;
      uint32_t addr = (a_[reg] + sext(fetch(), 1)) & 0xFFFFFF;
      const int nbytes = isLong ? 4 : 2;
      if (toMem) {
        for (int i = 0; i < nbytes; ++i) {
          const int sh = (nbytes - 1 - i) * 8;
          bus_->writeByte(addr, static_cast<uint8_t>(d_[dr] >> sh));
          addr = (addr + 2) & 0xFFFFFF;
        }
      } else {
        uint32_t v = 0;
        for (int i = 0; i < nbytes; ++i) {
          v = (v << 8) | bus_->readByte(addr);
          addr = (addr + 2) & 0xFFFFFF;
        }
        d_[dr] = isLong ? v : ((d_[dr] & 0xFFFF0000U) | v);
      }
      cycles_ += isLong ? 24 : 16;
      return;
    }
    bitOp(op, false);
    return;
  }
  const int type = (op >> 9) & 7;
  if (type == 4) {
    bitOp(op, true);
    return;
  }
  const int sz = sizeField((op >> 6) & 3);
  if (type == 7 || sz < 0) {
    illegal();
    return;
  }
  // ORI / ANDI / EORI to CCR or SR.
  if ((type == 0 || type == 1 || type == 5) && mode == 7 && reg == 4) {
    if (sz > 1) {
      illegal();
      return;
    }
    const uint32_t imm = fetch();
    const auto apply = [type](uint32_t a, uint32_t b) {
      return type == 0 ? (a | b) : (type == 1 ? (a & b) : (a ^ b));
    };
    if (sz == 0) {
      const uint32_t r = apply(sr_ & 0xFF, imm & 0xFF);
      sr_ = static_cast<uint16_t>((sr_ & 0xFF00) | (r & 0x1F));
    } else {
      if (!supervisor()) {
        pc_ = ppc_ + 2;
        privilege();
        return;
      }
      setSR(static_cast<uint16_t>(apply(sr_, imm)));
    }
    cycles_ += 20;
    return;
  }
  if (!eaValid(mode, reg, type == 6 ? kAlterable : kAlterable)) {
    illegal();
    return;
  }
  uint32_t imm;
  if (sz == 2) {
    const uint32_t hi = fetch();
    imm = (hi << 16) | fetch();
  } else {
    imm = fetch() & kMask[sz];
  }
  const Ea e = ea(mode, reg, sz);
  const uint32_t dst = eaRead(e, sz);
  uint32_t res = 0;
  const bool isDn = mode == 0;
  switch (type) {
    case 0:
      res = doLogic(dst | imm, sz);
      break;
    case 1:
      res = doLogic(dst & imm, sz);
      break;
    case 2:
      res = doSub(imm, dst, sz, false, true, false);
      break;
    case 3:
      res = doAdd(imm, dst, sz, false, true);
      break;
    case 5:
      res = doLogic(dst ^ imm, sz);
      break;
    default:
      res = doSub(imm, dst, sz, false, false, false);
      break;
  }
  if (type != 6) eaWrite(e, sz, res);
  if (type == 6) {
    cycles_ += sz == 2 ? (isDn ? 14 : 12) : 8;
  } else if (sz == 2) {
    cycles_ += isDn ? 16 : 20;
  } else {
    cycles_ += isDn ? 8 : 12;
  }
}

// ---------------------------------------------------------------------------
// MOVE
// ---------------------------------------------------------------------------

void M68000::move(uint16_t op) {
  const int sz = (op >> 12) == 1 ? 0 : ((op >> 12) == 3 ? 1 : 2);
  const int sm = (op >> 3) & 7, sr = op & 7;
  const int dm = (op >> 6) & 7, dr = (op >> 9) & 7;
  const uint32_t srcAllowed = sz == 0 ? (kAll & ~2U) : kAll;
  if (!eaValid(sm, sr, srcAllowed)) {
    illegal();
    return;
  }
  if (dm == 1) {  // MOVEA
    if (sz == 0) {
      illegal();
      return;
    }
    const Ea s = ea(sm, sr, sz);
    a_[dr] = sext(eaRead(s, sz), sz);
    cycles_ += 4;
    return;
  }
  if (!eaValid(dm, dr, kAlterable)) {
    illegal();
    return;
  }
  const Ea s = ea(sm, sr, sz);
  const uint32_t v = eaRead(s, sz);
  const Ea d = ea(dm, dr, sz);
  if (dm == 4) cycles_ -= sz == 2 ? 2 : 2;
  doLogic(v, sz);
  eaWrite(d, sz, v);
  cycles_ += 4;
}

// ---------------------------------------------------------------------------
// Group 4: miscellaneous
// ---------------------------------------------------------------------------

void M68000::movem(uint16_t op) {
  const int mode = (op >> 3) & 7, reg = op & 7;
  const bool toRegs = (op & 0x400) != 0;
  const int sz = (op & 0x40) != 0 ? 2 : 1;
  const uint16_t mask = fetch();
  const uint32_t allowed =
      toRegs ? (kControl | (1U << 3)) : (kCtlAlt | (1U << 4));
  if (!eaValid(mode, reg, allowed)) {
    illegal();
    return;
  }
  int n = 0;
  for (int i = 0; i < 16; ++i) n += (mask >> i) & 1;
  const uint32_t base = cycles_;
  const int k = eaKind(mode, reg);
  uint32_t addr;
  if (k == 3 || k == 4) {
    addr = a_[reg];
  } else {
    addr = ea(mode, reg, 1).addr;
  }
  const uint32_t step = sz == 2 ? 4U : 2U;
  if (toRegs) {
    for (int i = 0; i < 16; ++i) {
      if ((mask & (1U << i)) == 0) continue;
      uint32_t v = rd(addr, sz);
      if (sz == 1) v = sext(v, 1);
      if (i < 8)
        d_[i] = v;
      else
        a_[i - 8] = v;
      addr += step;
    }
    if (k == 3) a_[reg] = addr;
  } else if (k == 4) {
    for (int i = 0; i < 16; ++i) {
      if ((mask & (1U << i)) == 0) continue;
      addr -= step;
      const int r = 15 - i;
      wr(addr, sz, r < 8 ? d_[r] : a_[r - 8]);
    }
    a_[reg] = addr;
  } else {
    for (int i = 0; i < 16; ++i) {
      if ((mask & (1U << i)) == 0) continue;
      wr(addr, sz, i < 8 ? d_[i] : a_[i - 8]);
      addr += step;
    }
  }
  const uint32_t unit = sz == 2 ? 8U : 4U;
  const uint32_t extra = (k == 3 || k == 4) ? 0U : eaCost(mode, reg, 1) - 4U;
  cycles_ =
      base + (toRegs ? 12U : 8U) + static_cast<uint32_t>(n) * unit + extra;
}

void M68000::group4(uint16_t op) {
  const int mode = (op >> 3) & 7, reg = op & 7;
  if ((op & 0xF1C0) == 0x41C0) {  // LEA
    if (!eaValid(mode, reg, kControl)) {
      illegal();
      return;
    }
    const uint32_t base = cycles_;
    const Ea e = ea(mode, reg, 1);
    const int k = eaKind(mode, reg);
    cycles_ = base + eaCost(mode, reg, 1) + ((k == 6 || k == 10) ? 2U : 0U);
    a_[(op >> 9) & 7] = e.addr;
    return;
  }
  if ((op & 0xF1C0) == 0x4180) {  // CHK
    if (!eaValid(mode, reg, kData)) {
      illegal();
      return;
    }
    const Ea e = ea(mode, reg, 1);
    const int32_t bound = static_cast<int32_t>(sext(eaRead(e, 1), 1));
    const int32_t dn = static_cast<int32_t>(sext(d_[(op >> 9) & 7], 1));
    cycles_ += 10;
    sr_ = static_cast<uint16_t>(sr_ & ~(kZ | kV | kC));
    if ((d_[(op >> 9) & 7] & 0xFFFF) == 0) sr_ |= kZ;
    sr_ = static_cast<uint16_t>(sr_ & ~kN);
    if (dn < 0) {
      sr_ |= kN;
      exception(6, pc_, 30);
    } else if (dn > bound) {
      exception(6, pc_, 28);
    }
    return;
  }
  // Fixed opcodes and the 0x4E.. family.
  if ((op & 0xFF00) == 0x4E00) {
    if ((op & 0xFFF0) == 0x4E40) {
      exception(32 + (op & 15), pc_, 34);
      return;
    }
    if ((op & 0xFFF8) == 0x4E50) {  // LINK
      const int16_t disp = static_cast<int16_t>(fetch());
      push32(a_[reg]);
      a_[reg] = a_[7];
      a_[7] += static_cast<uint32_t>(static_cast<int32_t>(disp));
      cycles_ += 16;
      return;
    }
    if ((op & 0xFFF8) == 0x4E58) {  // UNLK
      a_[7] = a_[reg];
      a_[reg] = pop32();
      cycles_ += 12;
      return;
    }
    if ((op & 0xFFF0) == 0x4E60) {  // MOVE USP
      if (!supervisor()) {
        privilege();
        return;
      }
      if ((op & 8) == 0)
        usp_ = a_[reg];
      else
        a_[reg] = usp_;
      cycles_ += 4;
      return;
    }
    if ((op & 0xFF80) == 0x4E80) {  // JSR / JMP
      static constexpr uint32_t kJmp[12] = {0,  0,  8,  0,  0,  10,
                                            14, 10, 12, 10, 14, 0};
      if (!eaValid(mode, reg, kControl)) {
        illegal();
        return;
      }
      const bool jsr = (op & 0x40) == 0;
      const uint32_t base = cycles_;
      const Ea e = ea(mode, reg, 1);
      if (jsr) push32(pc_);
      pc_ = e.addr;
      cycles_ = base + kJmp[eaKind(mode, reg)] + (jsr ? 8U : 0U);
      return;
    }
    switch (op) {
      case 0x4E70:
        if (!supervisor())
          privilege();
        else
          cycles_ += 132;
        return;
      case 0x4E71:
        cycles_ += 4;
        return;
      case 0x4E72:
        if (!supervisor()) {
          privilege();
          return;
        }
        setSR(fetch());
        stopped_ = true;
        cycles_ += 4;
        return;
      case 0x4E73: {
        if (!supervisor()) {
          privilege();
          return;
        }
        const uint16_t s = pop16();
        pc_ = pop32();
        setSR(s);
        cycles_ += 20;
        return;
      }
      case 0x4E75:
        pc_ = pop32();
        cycles_ += 16;
        return;
      case 0x4E76:
        cycles_ += 4;
        if ((sr_ & kV) != 0) exception(7, pc_, 30);
        return;
      case 0x4E77: {
        const uint16_t c = pop16();
        sr_ = static_cast<uint16_t>((sr_ & 0xFFE0) | (c & 0x1F));
        pc_ = pop32();
        cycles_ += 20;
        return;
      }
      default:
        illegal();
        return;
    }
  }
  if (op == 0x4AFC) {
    illegal();
    return;
  }

  const int hi = (op >> 8) & 0xF;
  const int szb = (op >> 6) & 3;
  if (hi == 0xC) {
    if (szb >= 2)
      movem(op);
    else
      illegal();
    return;
  }
  if (hi == 0x8) {
    if (szb == 0) {  // NBCD
      if (!eaValid(mode, reg, kAlterable)) {
        illegal();
        return;
      }
      const Ea e = ea(mode, reg, 0);
      const uint8_t r = bcd(2, 0, eaRead(e, 0));
      eaWrite(e, 0, r);
      cycles_ += mode == 0 ? 6 : 8;
    } else if (szb == 1) {
      if (mode == 0) {  // SWAP
        d_[reg] = (d_[reg] << 16) | (d_[reg] >> 16);
        doLogic(d_[reg], 2);
        cycles_ += 4;
      } else {  // PEA
        if (!eaValid(mode, reg, kControl)) {
          illegal();
          return;
        }
        const uint32_t base = cycles_;
        const Ea e = ea(mode, reg, 1);
        const int k = eaKind(mode, reg);
        cycles_ =
            base + eaCost(mode, reg, 1) + ((k == 6 || k == 10) ? 2U : 0U) + 8U;
        push32(e.addr);
      }
    } else if (mode == 0) {  // EXT
      if (szb == 2) {
        d_[reg] = (d_[reg] & 0xFFFF0000U) | (sext(d_[reg], 0) & 0xFFFF);
        doLogic(d_[reg], 1);
      } else {
        d_[reg] = sext(d_[reg], 1);
        doLogic(d_[reg], 2);
      }
      cycles_ += 4;
    } else {
      movem(op);
    }
    return;
  }
  if (hi == 0xA) {
    if (szb == 3) {  // TAS
      if (!eaValid(mode, reg, kAlterable)) {
        illegal();
        return;
      }
      const Ea e = ea(mode, reg, 0);
      const uint32_t v = eaRead(e, 0);
      doLogic(v, 0);
      eaWrite(e, 0, v | 0x80);
      cycles_ += mode == 0 ? 4 : 10;
    } else {  // TST
      if (!eaValid(mode, reg, kAlterable)) {
        illegal();
        return;
      }
      const Ea e = ea(mode, reg, szb);
      doLogic(eaRead(e, szb), szb);
      cycles_ += 4;
    }
    return;
  }
  // 0x40.. NEGX / MOVE from SR, 0x42.. CLR, 0x44.. NEG / MOVE to CCR,
  // 0x46.. NOT / MOVE to SR.
  if (hi != 0x0 && hi != 0x2 && hi != 0x4 && hi != 0x6) {
    illegal();
    return;
  }
  if (szb == 3) {
    if (hi == 0x0) {  // MOVE from SR
      if (!eaValid(mode, reg, kAlterable)) {
        illegal();
        return;
      }
      const Ea e = ea(mode, reg, 1);
      eaWrite(e, 1, sr_);
      cycles_ += mode == 0 ? 6 : 8;
    } else if (hi == 0x4 || hi == 0x6) {
      if (hi == 0x6 && !supervisor()) {
        privilege();
        return;
      }
      if (!eaValid(mode, reg, kData)) {
        illegal();
        return;
      }
      const Ea e = ea(mode, reg, 1);
      const uint32_t v = eaRead(e, 1);
      if (hi == 0x4)
        sr_ = static_cast<uint16_t>((sr_ & 0xFF00) | (v & 0x1F));
      else
        setSR(static_cast<uint16_t>(v));
      cycles_ += 12;
    } else {
      illegal();
    }
    return;
  }
  if (!eaValid(mode, reg, kAlterable)) {
    illegal();
    return;
  }
  const Ea e = ea(mode, reg, szb);
  const uint32_t v = eaRead(e, szb);
  uint32_t res = 0;
  switch (hi) {
    case 0x0:
      res = doSub(v, 0, szb, true, true, true);
      break;
    case 0x2:
      res = 0;
      sr_ = static_cast<uint16_t>((sr_ & ~(kN | kV | kC)) | kZ);
      break;
    case 0x4:
      res = doSub(v, 0, szb, false, true, false);
      break;
    default:
      res = doLogic(~v, szb);
      break;
  }
  eaWrite(e, szb, res);
  if (mode == 0)
    cycles_ += szb == 2 ? 6 : 4;
  else
    cycles_ += szb == 2 ? 12 : 8;
}

// ---------------------------------------------------------------------------
// Group 5: ADDQ / SUBQ / Scc / DBcc, group 6: branches
// ---------------------------------------------------------------------------

void M68000::group5(uint16_t op) {
  const int mode = (op >> 3) & 7, reg = op & 7;
  if ((op & 0xC0) == 0xC0) {
    const int c = (op >> 8) & 0xF;
    if (mode == 1) {  // DBcc
      const uint32_t base = pc_;
      const uint32_t disp = sext(fetch(), 1);
      if (cond(c)) {
        cycles_ += 12;
        return;
      }
      const uint32_t w = (d_[reg] - 1) & 0xFFFF;
      d_[reg] = (d_[reg] & 0xFFFF0000U) | w;
      if (w != 0xFFFF) {
        pc_ = base + disp;
        cycles_ += 10;
      } else {
        cycles_ += 14;
      }
      return;
    }
    if (!eaValid(mode, reg, kAlterable)) {
      illegal();
      return;
    }
    const Ea e = ea(mode, reg, 0);
    const bool t = cond(c);
    eaWrite(e, 0, t ? 0xFF : 0);
    cycles_ += mode == 0 ? (t ? 6 : 4) : 8;
    return;
  }
  const int sz = static_cast<int>((op >> 6) & 3);
  uint32_t data = (op >> 9) & 7;
  if (data == 0) data = 8;
  const bool sub = (op & 0x100) != 0;
  if (mode == 1) {
    if (sz == 0) {
      illegal();
      return;
    }
    a_[reg] = sub ? a_[reg] - data : a_[reg] + data;
    cycles_ += 8;
    return;
  }
  if (!eaValid(mode, reg, kAlterable)) {
    illegal();
    return;
  }
  const Ea e = ea(mode, reg, sz);
  const uint32_t v = eaRead(e, sz);
  const uint32_t res = sub ? doSub(data, v, sz, false, true, false)
                           : doAdd(data, v, sz, false, true);
  eaWrite(e, sz, res);
  if (mode == 0)
    cycles_ += sz == 2 ? 8 : 4;
  else
    cycles_ += sz == 2 ? 12 : 8;
}

void M68000::group6(uint16_t op) {
  const int c = (op >> 8) & 0xF;
  const uint32_t base = pc_;
  uint32_t disp = sext(op & 0xFF, 0);
  const bool wordForm = (op & 0xFF) == 0;
  if (wordForm) disp = sext(fetch(), 1);
  if (c == 1) {  // BSR
    push32(pc_);
    pc_ = base + disp;
    cycles_ += 18;
    return;
  }
  if (cond(c)) {
    pc_ = base + disp;
    cycles_ += 10;
  } else {
    cycles_ += wordForm ? 12 : 8;
  }
}

// ---------------------------------------------------------------------------
// Groups 8, 9, B, C, D: logic, arithmetic, multiply / divide
// ---------------------------------------------------------------------------

namespace {

uint32_t cyclesDivu(uint32_t dividend, uint16_t divisor) {
  uint32_t mcycles = 38;
  const uint32_t hdivisor = static_cast<uint32_t>(divisor) << 16;
  for (int i = 0; i < 15; ++i) {
    if (static_cast<int32_t>(dividend) < 0) {
      dividend <<= 1;
      dividend -= hdivisor;
    } else {
      dividend <<= 1;
      if (dividend >= hdivisor) {
        dividend -= hdivisor;
        mcycles += 1;
      } else {
        mcycles += 2;
      }
    }
  }
  return mcycles * 2;
}

uint32_t cyclesDivs(int32_t dividend, int16_t divisor) {
  uint32_t mcycles = dividend < 0 ? 7 : 6;
  const uint32_t adividend = dividend < 0 ? 0U - static_cast<uint32_t>(dividend)
                                          : static_cast<uint32_t>(dividend);
  const int32_t sdiv = divisor;
  const uint32_t adivisor = static_cast<uint32_t>(sdiv < 0 ? -sdiv : sdiv);
  if ((adividend >> 16) >= adivisor) return (mcycles + 2) * 2;
  mcycles += 55;
  if (divisor >= 0) mcycles += dividend < 0 ? 1U : static_cast<uint32_t>(-1);
  uint32_t aquot = adividend / adivisor;
  for (int i = 0; i < 15; ++i) {
    if (static_cast<int16_t>(aquot) >= 0) mcycles += 1;
    aquot <<= 1;
  }
  return mcycles * 2;
}

inline uint32_t popcount16(uint32_t v) {
  uint32_t n = 0;
  for (; v != 0; v &= v - 1) ++n;
  return n;
}

}  // namespace

void M68000::group8(uint16_t op) {
  const int mode = (op >> 3) & 7, reg = op & 7;
  const int dn = (op >> 9) & 7;
  if ((op & 0x1F0) == 0x100) {  // SBCD
    if ((op & 8) == 0) {
      const uint8_t r = bcd(1, d_[reg], d_[dn]);
      d_[dn] = (d_[dn] & 0xFFFFFF00U) | r;
      cycles_ += 6;
    } else {
      a_[reg] -= reg == 7 ? 2U : 1U;
      const uint32_t s = rd(a_[reg], 0);
      a_[dn] -= dn == 7 ? 2U : 1U;
      const uint32_t d = rd(a_[dn], 0);
      wr(a_[dn], 0, bcd(1, s, d));
      cycles_ += 18;
    }
    return;
  }
  if ((op & 0xC0) == 0xC0) {  // DIVU / DIVS
    if (!eaValid(mode, reg, kData)) {
      illegal();
      return;
    }
    const Ea e = ea(mode, reg, 1);
    const uint32_t divisor = eaRead(e, 1);
    const uint32_t dividend = d_[dn];
    if (divisor == 0) {
      sr_ = static_cast<uint16_t>(sr_ & ~kC);
      exception(5, pc_, 38);
      return;
    }
    sr_ = static_cast<uint16_t>(sr_ & ~(kN | kZ | kV | kC));
    if ((op & 0x100) == 0) {
      if ((dividend >> 16) >= divisor) {
        sr_ |= static_cast<uint16_t>(kV | kN);
        cycles_ += 10;
        return;
      }
      const uint32_t q = dividend / divisor, r = dividend % divisor;
      d_[dn] = (r << 16) | (q & 0xFFFF);
      setNZ(q, 1);
      cycles_ += cyclesDivu(dividend, static_cast<uint16_t>(divisor));
    } else {
      const int32_t sd = static_cast<int32_t>(dividend);
      const int32_t sv = static_cast<int32_t>(sext(divisor, 1));
      const int64_t q = static_cast<int64_t>(sd) / sv;
      const int64_t r = static_cast<int64_t>(sd) % sv;
      if (q > 32767 || q < -32768) {
        sr_ |= static_cast<uint16_t>(kV | kN);
        cycles_ += cyclesDivs(sd, static_cast<int16_t>(divisor));
        return;
      }
      d_[dn] = (static_cast<uint32_t>(r) << 16) |
               (static_cast<uint32_t>(q) & 0xFFFF);
      setNZ(static_cast<uint32_t>(q), 1);
      cycles_ += cyclesDivs(sd, static_cast<int16_t>(divisor));
    }
    return;
  }
  const int sz = static_cast<int>((op >> 6) & 3);
  if ((op & 0x100) != 0) {  // OR Dn,<ea>
    if (!eaValid(mode, reg, kMemory)) {
      illegal();
      return;
    }
    const Ea e = ea(mode, reg, sz);
    eaWrite(e, sz, doLogic(d_[dn] | eaRead(e, sz), sz));
    cycles_ += sz == 2 ? 12 : 8;
  } else {
    if (!eaValid(mode, reg, kData)) {
      illegal();
      return;
    }
    const int k = eaKind(mode, reg);
    const Ea e = ea(mode, reg, sz);
    const uint32_t r = doLogic(d_[dn] | eaRead(e, sz), sz);
    d_[dn] = (d_[dn] & ~kMask[sz]) | r;
    cycles_ += sz == 2 ? ((k == 0 || k == 11) ? 8U : 6U) : 4U;
  }
}

void M68000::groupC(uint16_t op) {
  const int mode = (op >> 3) & 7, reg = op & 7;
  const int dn = (op >> 9) & 7;
  if ((op & 0x1F0) == 0x100) {  // ABCD
    if ((op & 8) == 0) {
      const uint8_t r = bcd(0, d_[reg], d_[dn]);
      d_[dn] = (d_[dn] & 0xFFFFFF00U) | r;
      cycles_ += 6;
    } else {
      a_[reg] -= reg == 7 ? 2U : 1U;
      const uint32_t s = rd(a_[reg], 0);
      a_[dn] -= dn == 7 ? 2U : 1U;
      const uint32_t d = rd(a_[dn], 0);
      wr(a_[dn], 0, bcd(0, s, d));
      cycles_ += 18;
    }
    return;
  }
  if ((op & 0xF1F8) == 0xC140) {
    std::swap(d_[dn], d_[reg]);
    cycles_ += 6;
    return;
  }
  if ((op & 0xF1F8) == 0xC148) {
    std::swap(a_[dn], a_[reg]);
    cycles_ += 6;
    return;
  }
  if ((op & 0xF1F8) == 0xC188) {
    std::swap(d_[dn], a_[reg]);
    cycles_ += 6;
    return;
  }
  if ((op & 0xC0) == 0xC0) {  // MULU / MULS
    if (!eaValid(mode, reg, kData)) {
      illegal();
      return;
    }
    const Ea e = ea(mode, reg, 1);
    const uint32_t src = eaRead(e, 1);
    uint32_t res, n;
    if ((op & 0x100) == 0) {
      res = (d_[dn] & 0xFFFF) * src;
      n = popcount16(src);
    } else {
      res = static_cast<uint32_t>(static_cast<int32_t>(sext(d_[dn], 1)) *
                                  static_cast<int32_t>(sext(src, 1)));
      n = popcount16((src ^ (src << 1)) & 0xFFFF);
    }
    d_[dn] = res;
    doLogic(res, 2);
    cycles_ += 38 + 2 * n;
    return;
  }
  const int sz = static_cast<int>((op >> 6) & 3);
  if ((op & 0x100) != 0) {
    if (!eaValid(mode, reg, kMemory)) {
      illegal();
      return;
    }
    const Ea e = ea(mode, reg, sz);
    eaWrite(e, sz, doLogic(d_[dn] & eaRead(e, sz), sz));
    cycles_ += sz == 2 ? 12 : 8;
  } else {
    if (!eaValid(mode, reg, kData)) {
      illegal();
      return;
    }
    const int k = eaKind(mode, reg);
    const Ea e = ea(mode, reg, sz);
    const uint32_t r = doLogic(d_[dn] & eaRead(e, sz), sz);
    d_[dn] = (d_[dn] & ~kMask[sz]) | r;
    cycles_ += sz == 2 ? ((k == 0 || k == 11) ? 8U : 6U) : 4U;
  }
}

void M68000::groupAddSub(uint16_t op, bool add) {
  const int mode = (op >> 3) & 7, reg = op & 7;
  const int dn = (op >> 9) & 7;
  const int opmode = (op >> 6) & 7;
  if (opmode == 3 || opmode == 7) {  // ADDA / SUBA
    const int sz = opmode == 3 ? 1 : 2;
    if (!eaValid(mode, reg, kAll)) {
      illegal();
      return;
    }
    const int k = eaKind(mode, reg);
    const Ea e = ea(mode, reg, sz);
    const uint32_t v = sext(eaRead(e, sz), sz);
    a_[dn] = add ? a_[dn] + v : a_[dn] - v;
    if (sz == 1)
      cycles_ += 8;
    else
      cycles_ += (k == 0 || k == 1 || k == 11) ? 8U : 6U;
    return;
  }
  const int sz = opmode & 3;
  if (opmode >= 4 && mode <= 1) {  // ADDX / SUBX
    const int rx = dn, ry = reg;
    if ((op & 8) == 0) {
      const uint32_t s = d_[ry] & kMask[sz], d = d_[rx] & kMask[sz];
      const uint32_t r =
          add ? doAdd(s, d, sz, true, true) : doSub(s, d, sz, true, true, true);
      d_[rx] = (d_[rx] & ~kMask[sz]) | r;
      cycles_ += sz == 2 ? 8 : 4;
    } else {
      const uint32_t stepY =
          sz == 0 ? (ry == 7 ? 2U : 1U) : (sz == 1 ? 2U : 4U);
      const uint32_t stepX =
          sz == 0 ? (rx == 7 ? 2U : 1U) : (sz == 1 ? 2U : 4U);
      a_[ry] -= stepY;
      const uint32_t s = rd(a_[ry], sz);
      a_[rx] -= stepX;
      const uint32_t d = rd(a_[rx], sz);
      const uint32_t r =
          add ? doAdd(s, d, sz, true, true) : doSub(s, d, sz, true, true, true);
      wr(a_[rx], sz, r);
      cycles_ += sz == 2 ? 30 : 18;
    }
    return;
  }
  if (opmode >= 4) {  // Dn,<ea>
    if (!eaValid(mode, reg, kMemory)) {
      illegal();
      return;
    }
    const Ea e = ea(mode, reg, sz);
    const uint32_t d = eaRead(e, sz);
    const uint32_t r = add ? doAdd(d_[dn], d, sz, false, true)
                           : doSub(d_[dn], d, sz, false, true, false);
    eaWrite(e, sz, r);
    cycles_ += sz == 2 ? 12 : 8;
    return;
  }
  if (!eaValid(mode, reg, sz == 0 ? (kAll & ~2U) : kAll)) {
    illegal();
    return;
  }
  const int k = eaKind(mode, reg);
  const Ea e = ea(mode, reg, sz);
  const uint32_t s = eaRead(e, sz);
  const uint32_t d = d_[dn] & kMask[sz];
  const uint32_t r =
      add ? doAdd(s, d, sz, false, true) : doSub(s, d, sz, false, true, false);
  d_[dn] = (d_[dn] & ~kMask[sz]) | r;
  if (sz == 2)
    cycles_ += (k == 0 || k == 1 || k == 11) ? 8U : 6U;
  else
    cycles_ += 4;
}

void M68000::groupB(uint16_t op) {
  const int mode = (op >> 3) & 7, reg = op & 7;
  const int dn = (op >> 9) & 7;
  const int opmode = (op >> 6) & 7;
  if (opmode == 3 || opmode == 7) {  // CMPA
    const int sz = opmode == 3 ? 1 : 2;
    if (!eaValid(mode, reg, kAll)) {
      illegal();
      return;
    }
    const Ea e = ea(mode, reg, sz);
    doSub(sext(eaRead(e, sz), sz), a_[dn], 2, false, false, false);
    cycles_ += 6;
    return;
  }
  const int sz = opmode & 3;
  if (opmode < 3) {  // CMP
    if (!eaValid(mode, reg, sz == 0 ? (kAll & ~2U) : kAll)) {
      illegal();
      return;
    }
    const Ea e = ea(mode, reg, sz);
    doSub(eaRead(e, sz), d_[dn] & kMask[sz], sz, false, false, false);
    cycles_ += sz == 2 ? 6 : 4;
    return;
  }
  if (mode == 1) {  // CMPM
    const uint32_t stepY = sz == 0 ? (reg == 7 ? 2U : 1U) : (sz == 1 ? 2U : 4U);
    const uint32_t stepX = sz == 0 ? (dn == 7 ? 2U : 1U) : (sz == 1 ? 2U : 4U);
    const uint32_t s = rd(a_[reg], sz);
    a_[reg] += stepY;
    const uint32_t d = rd(a_[dn], sz);
    a_[dn] += stepX;
    doSub(s, d, sz, false, false, false);
    cycles_ += sz == 2 ? 20 : 12;
    return;
  }
  if (!eaValid(mode, reg, kAlterable)) {  // EOR Dn,<ea>
    illegal();
    return;
  }
  const Ea e = ea(mode, reg, sz);
  eaWrite(e, sz, doLogic(d_[dn] ^ eaRead(e, sz), sz));
  if (mode == 0)
    cycles_ += sz == 2 ? 8 : 4;
  else
    cycles_ += sz == 2 ? 12 : 8;
}

void M68000::groupE(uint16_t op) {
  const int mode = (op >> 3) & 7, reg = op & 7;
  if ((op & 0xC0) == 0xC0) {  // memory shift by one
    if (!eaValid(mode, reg, kMemory)) {
      illegal();
      return;
    }
    const int type = ((op >> 9) & 3) | ((op & 0x100) != 0 ? 4 : 0);
    const Ea e = ea(mode, reg, 1);
    eaWrite(e, 1, shift(type, eaRead(e, 1), 1, 1));
    cycles_ += 8;
    return;
  }
  const int sz = static_cast<int>((op >> 6) & 3);
  const int type = ((op >> 3) & 3) | ((op & 0x100) != 0 ? 4 : 0);
  int count;
  if ((op & 0x20) != 0) {
    count = static_cast<int>(d_[(op >> 9) & 7] & 63);
  } else {
    count = (op >> 9) & 7;
    if (count == 0) count = 8;
  }
  const uint32_t r = shift(type, d_[reg], count, sz);
  d_[reg] = (d_[reg] & ~kMask[sz]) | r;
  cycles_ += (sz == 2 ? 8U : 6U) + 2U * static_cast<uint32_t>(count);
}

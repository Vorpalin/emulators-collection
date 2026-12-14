#include "emulators/audio/ym2612/YM2612.hh"

#include <algorithm>
#include <cmath>

namespace {

constexpr int kEnvMax = 1023;

/// Detune table: 4 values of DT1 (the sign comes from bit 2) by key code.
constexpr int8_t kDetune[4][32] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
     0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
     2, 3, 3, 3, 4, 4, 4, 5, 5, 6, 6, 7, 8, 8, 8, 8},
    {1, 1, 1, 1, 2, 2, 2, 2,  2,  3,  3,  3,  4,  4,  4,  5,
     5, 6, 6, 7, 8, 8, 9, 10, 11, 12, 13, 14, 16, 16, 16, 16},
    {2, 2, 2, 2,  2,  3,  3,  3,  4,  4,  4,  5,  5,  6,  6,  7,
     8, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 20, 22, 22, 22, 22}};

/// Envelope increments, 8 steps per row (rows 0-15, attack row 17 unused here,
/// row 18 = no change).
constexpr uint8_t kEgInc[19 * 8] = {
    0, 1, 0, 1, 0,  1,  0,  1,  0,  1,  0,  1,  1, 1, 0, 1, 0, 1, 1, 1, 0, 1,
    1, 1, 0, 1, 1,  1,  1,  1,  1,  1,  1,  1,  1, 1, 1, 1, 1, 1, 1, 1, 1, 2,
    1, 1, 1, 2, 1,  2,  1,  2,  1,  2,  1,  2,  1, 2, 2, 2, 1, 2, 2, 2, 2, 2,
    2, 2, 2, 2, 2,  2,  2,  2,  2,  4,  2,  2,  2, 4, 2, 4, 2, 4, 2, 4, 2, 4,
    2, 4, 4, 4, 2,  4,  4,  4,  4,  4,  4,  4,  4, 4, 4, 4, 4, 4, 4, 8, 4, 4,
    4, 8, 4, 8, 4,  8,  4,  8,  4,  8,  4,  8,  8, 8, 4, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 16, 16, 16, 16, 16, 16, 16, 16, 0, 0, 0, 0, 0, 0, 0, 0};

constexpr int kLfoPeriod[8] = {108, 77, 71, 67, 62, 44, 8, 5};
constexpr int kAmsShift[4] = {8, 3, 1, 0};
constexpr double kPmCents[8] = {0, 3.4, 6.7, 10, 14, 20, 40, 80};
constexpr int kOpOfOffset[4] = {0, 2, 1, 3};  // register order OP1,OP3,OP2,OP4

struct Tables {
  std::array<uint16_t, 256> logsin{};
  std::array<uint16_t, 256> exp{};
  std::array<uint8_t, 128> egSelect{};
  std::array<uint8_t, 128> egShift{};
  std::array<std::array<int, 128>, 8> pm{};

  Tables() {
    const double pi = std::acos(-1.0);
    for (std::size_t i = 0; i < 256; ++i) {
      const double di = static_cast<double>(i);
      logsin[i] = static_cast<uint16_t>(
          std::lround(-std::log2(std::sin((di + 0.5) * pi / 512.0)) * 256.0));
      exp[i] = static_cast<uint16_t>(
          std::lround((std::pow(2.0, (255.0 - di) / 256.0) - 1.0) * 1024.0));
    }
    for (int i = 0; i < 128; ++i) {
      uint8_t sel = 18 * 8, shift = 0;
      if (i >= 96) {
        sel = 16 * 8;
      } else if (i >= 32) {
        const int r = i - 32;
        if (r < 48) {
          sel = static_cast<uint8_t>((r & 3) * 8);
          shift = static_cast<uint8_t>(11 - (r >> 2));
        } else {
          const int group = (r - 48) >> 2;
          sel = static_cast<uint8_t>(
              (group == 3 ? 16 : 4 + 4 * group + (r & 3)) * 8);
        }
      }
      egSelect[static_cast<std::size_t>(i)] = sel;
      egShift[static_cast<std::size_t>(i)] = shift;
    }
    for (std::size_t p = 0; p < 8; ++p) {
      for (int s = 0; s < 128; ++s) {
        const double tri = s < 32   ? s / 32.0
                           : s < 96 ? (64 - s) / 32.0
                                    : (s - 128) / 32.0;
        pm[p][static_cast<std::size_t>(s)] = static_cast<int>(
            std::lround(65536.0 * std::pow(2.0, kPmCents[p] * tri / 1200.0)));
      }
    }
  }
};

const Tables &tables() {
  static const Tables t;
  return t;
}

inline int keyCode(int fnum, int block) {
  const int f11 = (fnum >> 10) & 1, f10 = (fnum >> 9) & 1;
  const int f9 = (fnum >> 8) & 1, f8 = (fnum >> 7) & 1;
  const int n3 = f11 != 0 ? (f10 | f9 | f8) : (f10 & f9 & f8);
  return (block << 2) | (f11 << 1) | n3;
}

}  // namespace

void YM2612::reset() {
  s_ = YM2612State{};
  samples_.clear();
  outPhase_ = 1.0;
  prevL_ = prevR_ = 0;
}

YM2612State YM2612::getState() const { return s_; }

// ---------------------------------------------------------------------------
// Registers
// ---------------------------------------------------------------------------

uint8_t YM2612::read(int) {
  uint8_t st = 0;
  if (s_.flagA) st |= 1;
  if (s_.flagB) st |= 2;
  if (s_.busyClocks > 0) st |= 0x80;
  return st;
}

void YM2612::write(int port, uint8_t value) {
  switch (port & 3) {
    case 0:
      s_.address[0] = value;
      break;
    case 1:
      writeRegister(0, s_.address[0], value);
      s_.busyClocks = 32;
      break;
    case 2:
      s_.address[1] = value;
      break;
    default:
      writeRegister(1, s_.address[1], value);
      s_.busyClocks = 32;
      break;
  }
}

void YM2612::writeTimerControl(uint8_t v) {
  const bool loadA = (v & 1) != 0, loadB = (v & 2) != 0;
  if (loadA && !s_.runA) s_.countA = s_.timerA;
  if (loadB && !s_.runB) s_.countB = s_.timerB;
  s_.runA = loadA;
  s_.runB = loadB;
  s_.enableA = (v & 4) != 0;
  s_.enableB = (v & 8) != 0;
  if ((v & 0x10) != 0) s_.flagA = false;
  if ((v & 0x20) != 0) s_.flagB = false;
  s_.ch3Mode = (v >> 6) & 3;
}

void YM2612::setKey(int channel, uint8_t mask) {
  auto &c = s_.ch[static_cast<std::size_t>(channel)];
  for (std::size_t i = 0; i < 4; ++i) {
    YMOperatorState &o = s_.op[static_cast<std::size_t>(channel)][i];
    const bool on = ((mask >> (4 + i)) & 1) != 0;
    if (on && !o.keyOn) {
      o.keyOn = true;
      o.phase = 0;
      int fnum = c.fnum, block = c.block;
      if (channel == 2 && s_.ch3Mode != 0 && i < 3) {
        const std::size_t src = i == 0 ? 1 : (i == 1 ? 2 : 0);
        fnum = s_.fnum3[src];
        block = s_.block3[src];
      }
      const int ksr = keyCode(fnum, block) >> (3 - o.ks);
      const int base = o.ar != 0 ? 32 + 2 * o.ar : 0;
      if (base + ksr >= 94) {
        o.volume = 0;
        o.eg = 1;
      } else {
        o.eg = 0;
      }
    } else if (!on && o.keyOn) {
      o.keyOn = false;
      if (o.eg != 4) o.eg = 3;
    }
  }
}

void YM2612::writeOperator(int channel, int op, uint8_t reg, uint8_t v) {
  YMOperatorState &o =
      s_.op[static_cast<std::size_t>(channel)][static_cast<std::size_t>(op)];
  switch (reg & 0xF0) {
    case 0x30:
      o.dt = (v >> 4) & 7;
      o.mul = v & 15;
      break;
    case 0x40:
      o.tl = v & 0x7F;
      break;
    case 0x50:
      o.ks = (v >> 6) & 3;
      o.ar = v & 0x1F;
      break;
    case 0x60:
      o.am = (v & 0x80) != 0;
      o.d1r = v & 0x1F;
      break;
    case 0x70:
      o.d2r = v & 0x1F;
      break;
    case 0x80:
      o.sl = (v >> 4) & 15;
      o.rr = v & 15;
      break;
    default:  // 0x90: SSG-EG is not emulated.
      break;
  }
}

void YM2612::writeRegister(int part, uint8_t reg, uint8_t v) {
  if (reg < 0x30) {
    if (part != 0) return;
    switch (reg) {
      case 0x22:
        s_.lfoEnable = (v & 8) != 0;
        s_.lfoFreq = v & 7;
        if (!s_.lfoEnable) {
          s_.lfoCount = 0;
          s_.lfoStep = 0;
        }
        break;
      case 0x24:
        s_.timerA = (s_.timerA & 3) | (v << 2);
        break;
      case 0x25:
        s_.timerA = (s_.timerA & 0x3FC) | (v & 3);
        break;
      case 0x26:
        s_.timerB = v;
        break;
      case 0x27:
        writeTimerControl(v);
        break;
      case 0x28: {
        const int c = v & 7;
        if (c != 3 && c != 7) setKey(c < 3 ? c : c - 1, v);
        break;
      }
      case 0x2A:
        s_.dacData = v;
        break;
      case 0x2B:
        s_.dacEnable = (v & 0x80) != 0;
        break;
      default:
        break;
    }
    return;
  }
  const int slot = reg & 3;
  if (slot == 3 && (reg & 0xF0) != 0xA0) return;
  const int channel = slot + part * 3;
  if (reg < 0xA0) {
    if (slot == 3) return;
    writeOperator(channel, kOpOfOffset[(reg >> 2) & 3], reg, v);
    return;
  }
  auto &c = s_.ch[static_cast<std::size_t>(channel < 6 ? channel : 5)];
  switch (reg & 0xFC) {
    case 0xA0:
      if (slot == 3) break;
      c.fnum = v | ((s_.latch & 7) << 8);
      c.block = (s_.latch >> 3) & 7;
      break;
    case 0xA4:
      s_.latch = v & 0x3F;
      break;
    case 0xA8:
      if (part == 0 && slot < 3) {
        s_.fnum3[static_cast<std::size_t>(slot)] = v | ((s_.latch & 7) << 8);
        s_.block3[static_cast<std::size_t>(slot)] = (s_.latch >> 3) & 7;
      }
      break;
    case 0xAC:
      if (part == 0) s_.latch = v & 0x3F;
      break;
    case 0xB0:
      if (slot == 3) break;
      c.fb = (v >> 3) & 7;
      c.alg = v & 7;
      break;
    case 0xB4:
      if (slot == 3) break;
      c.left = (v & 0x80) != 0;
      c.right = (v & 0x40) != 0;
      c.ams = (v >> 4) & 3;
      c.pms = v & 7;
      break;
    default:
      break;
  }
}

// ---------------------------------------------------------------------------
// Synthesis
// ---------------------------------------------------------------------------

void YM2612::advanceEnvelope(YMOperatorState &o, int kcode) {
  if (o.eg == 4) return;
  const Tables &t = tables();
  const int ksr = kcode >> (3 - o.ks);
  const uint32_t cnt = s_.egCount;
  int base = 0;
  switch (o.eg) {
    case 0:
      base = o.ar != 0 ? 32 + 2 * o.ar : 0;
      break;
    case 1:
      base = o.d1r != 0 ? 32 + 2 * o.d1r : 0;
      break;
    case 2:
      base = o.d2r != 0 ? 32 + 2 * o.d2r : 0;
      break;
    default:
      base = 34 + 4 * o.rr;
      break;
  }
  const std::size_t idx = static_cast<std::size_t>(std::min(base + ksr, 127));
  const uint32_t shift = t.egShift[idx];
  if ((cnt & ((1U << shift) - 1U)) != 0) return;
  const int inc = kEgInc[t.egSelect[idx] + ((cnt >> shift) & 7U)];
  switch (o.eg) {
    case 0:
      o.volume += ((~o.volume) * inc) >> 4;
      if (o.volume <= 0) {
        o.volume = 0;
        o.eg = 1;
      }
      break;
    case 1:
      o.volume += inc;
      if (o.volume >= (o.sl == 15 ? 31 : o.sl) * 32) o.eg = 2;
      break;
    case 2:
      o.volume = std::min(o.volume + inc, kEnvMax);
      break;
    default:
      o.volume += inc;
      if (o.volume >= kEnvMax) {
        o.volume = kEnvMax;
        o.eg = 4;
      }
      break;
  }
}

int YM2612::operatorOutput(YMOperatorState &o, int phaseOffset,
                           int amAtt) const {
  const Tables &t = tables();
  const int p = (static_cast<int>(o.phase >> 10) + phaseOffset) & 0x3FF;
  int idx = p & 0xFF;
  if ((p & 0x100) != 0) idx ^= 0xFF;
  int env = o.volume + (o.tl << 3) + (o.am ? amAtt : 0);
  if (env > kEnvMax) env = kEnvMax;
  const int att = t.logsin[static_cast<std::size_t>(idx)] + (env << 2);
  const int shift = att >> 8;
  if (shift > 13) return 0;
  const int mag =
      ((t.exp[static_cast<std::size_t>(att & 0xFF)] | 0x400) << 2) >> shift;
  return (p & 0x200) != 0 ? -mag : mag;
}

int YM2612::channelOutputFor(int ch, int amAtt, int lfoStep) {
  const Tables &t = tables();
  YMChannelState &c = s_.ch[static_cast<std::size_t>(ch)];
  auto &ops = s_.op[static_cast<std::size_t>(ch)];
  const int pmMul = (s_.lfoEnable && c.pms != 0)
                        ? t.pm[static_cast<std::size_t>(c.pms)]
                              [static_cast<std::size_t>(lfoStep)]
                        : 65536;
  std::array<uint32_t, 4> inc{};
  for (std::size_t i = 0; i < 4; ++i) {
    int fnum = c.fnum, block = c.block;
    if (ch == 2 && s_.ch3Mode != 0 && i < 3) {
      const std::size_t src = i == 0 ? 1 : (i == 1 ? 2 : 0);
      fnum = s_.fnum3[src];
      block = s_.block3[src];
    }
    const YMOperatorState &o = ops[i];
    const int f =
        pmMul == 65536
            ? fnum
            : static_cast<int>((static_cast<int64_t>(fnum) * pmMul) >> 16);
    int base = static_cast<int>((static_cast<uint32_t>(f) << block) >> 1);
    const int kc = keyCode(fnum, block);
    const int dtv = kDetune[o.dt & 3][kc];
    base = (base + ((o.dt & 4) != 0 ? -dtv : dtv)) & 0x1FFFF;
    inc[i] = o.mul != 0
                 ? static_cast<uint32_t>(base) * static_cast<uint32_t>(o.mul)
                 : static_cast<uint32_t>(base) >> 1;
  }
  const int fbMod = c.fb != 0 ? ((c.out1 + c.out2) >> (10 - c.fb)) : 0;
  const int o1 = operatorOutput(ops[0], fbMod, amAtt);
  int o2 = 0, o3 = 0, o4 = 0, out = 0;
  switch (c.alg) {
    case 0:
      o2 = operatorOutput(ops[1], o1 >> 1, amAtt);
      o3 = operatorOutput(ops[2], o2 >> 1, amAtt);
      o4 = operatorOutput(ops[3], o3 >> 1, amAtt);
      out = o4;
      break;
    case 1:
      o2 = operatorOutput(ops[1], 0, amAtt);
      o3 = operatorOutput(ops[2], (o1 + o2) >> 1, amAtt);
      o4 = operatorOutput(ops[3], o3 >> 1, amAtt);
      out = o4;
      break;
    case 2:
      o2 = operatorOutput(ops[1], 0, amAtt);
      o3 = operatorOutput(ops[2], o2 >> 1, amAtt);
      o4 = operatorOutput(ops[3], (o1 + o3) >> 1, amAtt);
      out = o4;
      break;
    case 3:
      o2 = operatorOutput(ops[1], o1 >> 1, amAtt);
      o3 = operatorOutput(ops[2], 0, amAtt);
      o4 = operatorOutput(ops[3], (o2 + o3) >> 1, amAtt);
      out = o4;
      break;
    case 4:
      o2 = operatorOutput(ops[1], o1 >> 1, amAtt);
      o3 = operatorOutput(ops[2], 0, amAtt);
      o4 = operatorOutput(ops[3], o3 >> 1, amAtt);
      out = o2 + o4;
      break;
    case 5:
      o2 = operatorOutput(ops[1], o1 >> 1, amAtt);
      o3 = operatorOutput(ops[2], o1 >> 1, amAtt);
      o4 = operatorOutput(ops[3], o1 >> 1, amAtt);
      out = o2 + o3 + o4;
      break;
    case 6:
      o2 = operatorOutput(ops[1], o1 >> 1, amAtt);
      o3 = operatorOutput(ops[2], 0, amAtt);
      o4 = operatorOutput(ops[3], 0, amAtt);
      out = o2 + o3 + o4;
      break;
    default:
      o2 = operatorOutput(ops[1], 0, amAtt);
      o3 = operatorOutput(ops[2], 0, amAtt);
      o4 = operatorOutput(ops[3], 0, amAtt);
      out = o1 + o2 + o3 + o4;
      break;
  }
  c.out2 = c.out1;
  c.out1 = o1;
  for (std::size_t i = 0; i < 4; ++i) {
    ops[i].phase = (ops[i].phase + inc[i]) & 0xFFFFF;
  }
  return std::clamp(out, -8192, 8191);
}

void YM2612::generate(int &left, int &right) {
  int am7 = 0;
  if (s_.lfoEnable) {
    if (++s_.lfoCount >= kLfoPeriod[s_.lfoFreq]) {
      s_.lfoCount = 0;
      s_.lfoStep = (s_.lfoStep + 1) & 127;
    }
    am7 = s_.lfoStep < 64 ? s_.lfoStep * 2 : (127 - s_.lfoStep) * 2;
  }
  if (++s_.egSub >= 3) {
    s_.egSub = 0;
    ++s_.egCount;
    for (std::size_t ch = 0; ch < 6; ++ch) {
      const YMChannelState &c = s_.ch[ch];
      for (std::size_t i = 0; i < 4; ++i) {
        int fnum = c.fnum, block = c.block;
        if (ch == 2 && s_.ch3Mode != 0 && i < 3) {
          const std::size_t src = i == 0 ? 1 : (i == 1 ? 2 : 0);
          fnum = s_.fnum3[src];
          block = s_.block3[src];
        }
        advanceEnvelope(s_.op[ch][i], keyCode(fnum, block));
      }
    }
  }
  left = right = 0;
  for (std::size_t ch = 0; ch < 6; ++ch) {
    YMChannelState &c = s_.ch[ch];
    int out;
    if (ch == 5 && s_.dacEnable) {
      out = (s_.dacData - 128) << 6;
    } else {
      out = channelOutputFor(static_cast<int>(ch), am7 >> kAmsShift[c.ams],
                             s_.lfoStep);
    }
    c.lastOut = out;
    if (c.left) left += out;
    if (c.right) right += out;
  }
}

// ---------------------------------------------------------------------------
// Clocking
// ---------------------------------------------------------------------------

void YM2612::step(uint32_t cpuCycles) {
  const int cycles = static_cast<int>(cpuCycles);
  s_.busyClocks = std::max(0, s_.busyClocks - cycles);

  s_.clocksA += cycles;
  while (s_.clocksA >= 72) {
    s_.clocksA -= 72;
    if (s_.runA && ++s_.countA >= 1024) {
      s_.countA = s_.timerA;
      if (s_.enableA) s_.flagA = true;
    }
  }
  s_.clocksB += cycles;
  while (s_.clocksB >= 1152) {
    s_.clocksB -= 1152;
    if (s_.runB && ++s_.countB >= 256) {
      s_.countB = s_.timerB;
      if (s_.enableB) s_.flagB = true;
    }
  }

  const double ratio = clockHz_ / 144.0 / sampleRate_;
  s_.sampleClocks += cycles;
  while (s_.sampleClocks >= 144) {
    s_.sampleClocks -= 144;
    int l = 0, r = 0;
    generate(l, r);
    const float fl = std::clamp(static_cast<float>(l) / 32768.0f, -1.0f, 1.0f);
    const float fr = std::clamp(static_cast<float>(r) / 32768.0f, -1.0f, 1.0f);
    while (outPhase_ < 1.0) {
      const float k = static_cast<float>(outPhase_);
      samples_.push_back(prevL_ + (fl - prevL_) * k);
      samples_.push_back(prevR_ + (fr - prevR_) * k);
      outPhase_ += ratio;
    }
    outPhase_ -= 1.0;
    prevL_ = fl;
    prevR_ = fr;
  }
}

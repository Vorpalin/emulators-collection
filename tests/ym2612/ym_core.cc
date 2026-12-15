// YM2612 checks: register protocol, pitch (zero crossings), operator levels,
// algorithms, feedback, envelopes, LFO, panning, DAC, timers, channel 3
// special mode, resampling and state round trip.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "emulators/audio/ym2612/YM2612.hh"

namespace {

int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                 \
    }                                                             \
  } while (0)

void wr(YM2612 &ym, int part, uint8_t reg, uint8_t v) {
  ym.write(part * 2, reg);
  ym.write(part * 2 + 1, v);
}

constexpr int kOffset[4] = {0, 8, 4,
                            12};  // OP1, OP2, OP3, OP4 register offsets

struct Voice {
  int alg = 7, fb = 0;
  int tl[4] = {127, 127, 127, 127};
  int mul[4] = {1, 1, 1, 1};
  int ar[4] = {31, 31, 31, 31};
  int d1r[4] = {0, 0, 0, 0};
  int d2r[4] = {0, 0, 0, 0};
  int sl[4] = {0, 0, 0, 0};
  int rr[4] = {15, 15, 15, 15};
  int am[4] = {0, 0, 0, 0};
  int fnum = 1230, block = 5;  // about 1 kHz
  int pan = 0xC0;
};

void program(YM2612 &ym, int ch, const Voice &v) {
  const int part = ch / 3, slot = ch % 3;
  for (int i = 0; i < 4; ++i) {
    const uint8_t o = static_cast<uint8_t>(kOffset[i] + slot);
    wr(ym, part, static_cast<uint8_t>(0x30 + o),
       static_cast<uint8_t>(v.mul[i]));
    wr(ym, part, static_cast<uint8_t>(0x40 + o), static_cast<uint8_t>(v.tl[i]));
    wr(ym, part, static_cast<uint8_t>(0x50 + o), static_cast<uint8_t>(v.ar[i]));
    wr(ym, part, static_cast<uint8_t>(0x60 + o),
       static_cast<uint8_t>(v.d1r[i] | (v.am[i] != 0 ? 0x80 : 0)));
    wr(ym, part, static_cast<uint8_t>(0x70 + o),
       static_cast<uint8_t>(v.d2r[i]));
    wr(ym, part, static_cast<uint8_t>(0x80 + o),
       static_cast<uint8_t>((v.sl[i] << 4) | v.rr[i]));
  }
  wr(ym, part, static_cast<uint8_t>(0xB0 + slot),
     static_cast<uint8_t>((v.fb << 3) | v.alg));
  wr(ym, part, static_cast<uint8_t>(0xB4 + slot), static_cast<uint8_t>(v.pan));
  wr(ym, part, static_cast<uint8_t>(0xA4 + slot),
     static_cast<uint8_t>((v.block << 3) | (v.fnum >> 8)));
  wr(ym, part, static_cast<uint8_t>(0xA0 + slot),
     static_cast<uint8_t>(v.fnum & 0xFF));
}

void key(YM2612 &ym, int ch, int mask) {
  wr(ym, 0, 0x28, static_cast<uint8_t>((mask << 4) | (ch < 3 ? ch : ch + 1)));
}

// Runs n native samples (144 clocks each); returns the channel's outputs.
std::vector<int> run(YM2612 &ym, int ch, int n) {
  std::vector<int> out;
  for (int i = 0; i < n; ++i) {
    ym.step(144);
    out.push_back(ym.channelOutput(ch));
  }
  return out;
}

int crossings(const std::vector<int> &s) {
  int n = 0, last = 0;
  for (int v : s) {
    if (v == 0) continue;
    const int sign = v > 0 ? 1 : -1;
    if (last != 0 && sign != last) ++n;
    last = sign;
  }
  return n;
}

int peak(const std::vector<int> &s, std::size_t from = 0) {
  int p = 0;
  for (std::size_t i = from; i < s.size(); ++i) p = std::max(p, std::abs(s[i]));
  return p;
}

Voice tone() {
  Voice v;
  v.tl[3] = 0;  // only operator 4 is audible in algorithm 7
  return v;
}

void testPitchAndLevel() {
  YM2612 ym;
  Voice v = tone();
  program(ym, 0, v);
  key(ym, 0, 0xF);
  auto s = run(ym, 0, 5327);  // 0.1 s
  CHECK(std::abs(crossings(s) - 200) <= 3);
  CHECK(peak(s) >= 8100 && peak(s) <= 8191);

  // Total level: TL 8 = 6 dB = half amplitude.
  v.tl[3] = 8;
  YM2612 b;
  program(b, 0, v);
  key(b, 0, 0xF);
  const auto h = run(b, 0, 600);
  CHECK(peak(h) >= 4000 && peak(h) <= 4200);
  // TL 127 is silent.
  v.tl[3] = 127;
  YM2612 q;
  program(q, 0, v);
  key(q, 0, 0xF);
  CHECK(peak(run(q, 0, 600)) == 0);

  // Frequency multiple doubles the pitch; MUL 0 halves it.
  v = tone();
  v.mul[3] = 2;
  YM2612 m;
  program(m, 0, v);
  key(m, 0, 0xF);
  CHECK(std::abs(crossings(run(m, 0, 5327)) - 400) <= 4);
  v.mul[3] = 0;
  YM2612 z;
  program(z, 0, v);
  key(z, 0, 0xF);
  CHECK(std::abs(crossings(run(z, 0, 5327)) - 100) <= 3);

  // One octave up through the block number.
  v = tone();
  v.block = 6;
  YM2612 o;
  program(o, 0, v);
  key(o, 0, 0xF);
  CHECK(std::abs(crossings(run(o, 0, 2664)) - 200) <= 3);  // 0.05 s at 2 kHz
}

void testKeyAndEnvelope() {
  YM2612 ym;
  program(ym, 0, tone());
  CHECK(peak(run(ym, 0, 200)) == 0);  // silent until key on
  key(ym, 0, 0xF);
  CHECK(peak(run(ym, 0, 200)) > 8000);
  key(ym, 0, 0);
  run(ym, 0, 3000);
  CHECK(ym.operatorVolume(0, 3) == 1023);
  CHECK(peak(run(ym, 0, 200)) == 0);

  // Slow attack: still silent early, rising afterwards.
  Voice v = tone();
  v.ar[3] = 10;
  YM2612 a;
  program(a, 0, v);
  key(a, 0, 0xF);
  run(a, 0, 100);
  CHECK(a.operatorVolume(0, 3) == 1023);
  int last = 1023;
  bool monotonic = true;
  for (int i = 0; i < 40; ++i) {
    run(a, 0, 100);
    const int vol = a.operatorVolume(0, 3);
    monotonic = monotonic && vol <= last;
    last = vol;
  }
  CHECK(monotonic);
  CHECK(last < 900);

  // Decay stops at the sustain level.
  v = tone();
  v.d1r[3] = 31;
  v.sl[3] = 4;
  YM2612 d;
  program(d, 0, v);
  key(d, 0, 0xF);
  run(d, 0, 3000);
  CHECK(d.operatorVolume(0, 3) >= 128 && d.operatorVolume(0, 3) <= 136);

  // Second decay keeps going to silence.
  v.d2r[3] = 31;
  YM2612 e;
  program(e, 0, v);
  key(e, 0, 0xF);
  run(e, 0, 6000);
  CHECK(e.operatorVolume(0, 3) == 1023);

  // Key off during the attack goes to release.
  YM2612 r;
  v = tone();
  v.ar[3] = 8;
  program(r, 0, v);
  key(r, 0, 0xF);
  run(r, 0, 300);
  key(r, 0, 0);
  run(r, 0, 4000);
  CHECK(r.operatorVolume(0, 3) == 1023);

  // Invalid channel numbers in the key-on register are ignored.
  YM2612 inv;
  program(inv, 0, tone());
  wr(inv, 0, 0x28, 0xF3);
  wr(inv, 0, 0x28, 0xF7);
  CHECK(peak(run(inv, 0, 200)) == 0);
}

void testAlgorithms() {
  // Algorithm 7 adds the four operators: two at -6 dB sum to full scale.
  Voice v;
  v.tl[0] = 8;
  v.tl[3] = 8;
  YM2612 ym;
  program(ym, 0, v);
  key(ym, 0, 0xF);
  const int p = peak(run(ym, 0, 600));
  CHECK(p >= 7800 && p <= 8191);

  // Algorithm 0: operators 1-3 only modulate; with them muted the output is
  // the plain sine of operator 4.
  Voice c = tone();
  c.alg = 0;
  YM2612 s;
  program(s, 0, c);
  key(s, 0, 0xF);
  CHECK(std::abs(crossings(run(s, 0, 5327)) - 200) <= 3);

  // Modulation by operator 1 (loud) changes the waveform of operator 2.
  Voice m;
  m.alg = 4;
  m.tl[1] = 0;  // carrier 2
  YM2612 plain;
  program(plain, 0, m);
  key(plain, 0, 0xF);
  const auto a = run(plain, 0, 400);
  m.tl[0] = 0;  // modulator audible
  YM2612 mod;
  program(mod, 0, m);
  key(mod, 0, 0xF);
  const auto b = run(mod, 0, 400);
  long diff = 0;
  for (std::size_t i = 0; i < a.size(); ++i) diff += std::abs(a[i] - b[i]);
  CHECK(diff > 100000);

  // Feedback changes the waveform of operator 1.
  Voice f;
  f.tl[0] = 0;
  YM2612 f0;
  program(f0, 0, f);
  key(f0, 0, 0xF);
  const auto w0 = run(f0, 0, 400);
  f.fb = 7;
  YM2612 f7;
  program(f7, 0, f);
  key(f7, 0, 0xF);
  const auto w7 = run(f7, 0, 400);
  diff = 0;
  for (std::size_t i = 0; i < w0.size(); ++i) diff += std::abs(w0[i] - w7[i]);
  CHECK(diff > 100000);
  CHECK(peak(w7) <= 8191);
}

void testLfo() {
  Voice v = tone();
  v.am[3] = 1;
  v.pan = 0xF0;  // both outputs, AMS 3
  YM2612 ym;
  program(ym, 0, v);
  wr(ym, 0, 0x22, 0x0F);  // LFO on, fastest
  key(ym, 0, 0xF);
  const auto s = run(ym, 0, 1400);
  int hi = 0, lo = 100000;
  for (std::size_t i = 100; i + 64 < s.size(); i += 64) {
    int p = 0;
    for (std::size_t j = i; j < i + 64; ++j) p = std::max(p, std::abs(s[j]));
    hi = std::max(hi, p);
    lo = std::min(lo, p);
  }
  CHECK(hi > 7000);
  CHECK(lo * 2 < hi);  // tremolo of several dB

  // Without the LFO the level is constant.
  YM2612 flat;
  program(flat, 0, v);
  key(flat, 0, 0xF);
  const auto t = run(flat, 0, 1400);
  int lo2 = 100000, hi2 = 0;
  for (std::size_t i = 100; i + 64 < t.size(); i += 64) {
    int p = 0;
    for (std::size_t j = i; j < i + 64; ++j) p = std::max(p, std::abs(t[j]));
    hi2 = std::max(hi2, p);
    lo2 = std::min(lo2, p);
  }
  CHECK(lo2 * 10 > hi2 * 9);

  // Vibrato: PMS changes the pitch over the LFO cycle (crossings differ).
  Voice p = tone();
  p.pan = 0xC7;  // PMS 7
  YM2612 vib;
  program(vib, 0, p);
  wr(vib, 0, 0x22, 0x0F);
  key(vib, 0, 0xF);
  const auto pv = run(vib, 0, 640);
  YM2612 novib;
  program(novib, 0, tone());
  key(novib, 0, 0xF);
  const auto np = run(novib, 0, 640);
  CHECK(crossings(pv) != crossings(np) || pv != np);
}

void testPanAndDac() {
  YM2612 ym;
  Voice v = tone();
  v.pan = 0x80;  // left only
  program(ym, 0, v);
  key(ym, 0, 0xF);
  ym.step(144 * 2000);
  double l = 0, r = 0;
  const auto &sm = ym.samples();
  CHECK(sm.size() >= 2 * 1700);
  for (std::size_t i = 0; i + 1 < sm.size(); i += 2) {
    l += std::fabs(sm[i]);
    r += std::fabs(sm[i + 1]);
  }
  CHECK(l > 100.0);
  CHECK(r == 0.0);
  ym.clearSamples();
  CHECK(ym.frameCount() == 0);

  // DAC replaces channel 6.
  YM2612 d;
  wr(d, 0, 0x2B, 0x80);
  wr(d, 0, 0x2A, 0xFF);
  d.step(144);
  CHECK(d.channelOutput(5) == 127 * 64);
  wr(d, 0, 0x2A, 0x00);
  d.step(144);
  CHECK(d.channelOutput(5) == -8192);
  wr(d, 0, 0x2A, 0xFF);
  d.step(144 * 200);
  const auto &ds = d.samples();
  CHECK(std::fabs(ds[ds.size() - 2] - 8128.0f / 32768.0f) < 0.01f);
  CHECK(std::fabs(ds[ds.size() - 1] - 8128.0f / 32768.0f) < 0.01f);
  // Disabled DAC: channel 6 is FM again (silent without key on).
  wr(d, 0, 0x2B, 0x00);
  d.step(144);
  CHECK(d.channelOutput(5) == 0);
}

void testTimersAndStatus() {
  YM2612 ym;
  CHECK(ym.read(0) == 0);
  // Timer A: NA = 1000 -> 24 counts of 72 clocks.
  wr(ym, 0, 0x24, 0xFA);
  wr(ym, 0, 0x25, 0x00);
  wr(ym, 0, 0x27, 0x05);  // load + enable A
  ym.step(1727);
  CHECK((ym.read(0) & 1) == 0);
  ym.step(1);
  CHECK((ym.read(0) & 1) == 1);
  CHECK((ym.read(2) & 1) == 1);  // same status on every port
  wr(ym, 0, 0x27, 0x15);         // reset flag A, keep running
  CHECK((ym.read(0) & 1) == 0);
  ym.step(1728);
  CHECK((ym.read(0) & 1) == 1);

  // Without the enable bit the flag is never raised.
  YM2612 noEn;
  wr(noEn, 0, 0x24, 0xFA);
  wr(noEn, 0, 0x27, 0x01);
  noEn.step(10000);
  CHECK((noEn.read(0) & 1) == 0);

  // Timer B: NB = 250 -> 6 counts of 1152 clocks.
  YM2612 b;
  wr(b, 0, 0x26, 250);
  wr(b, 0, 0x27, 0x0A);
  b.step(6911);
  CHECK((b.read(0) & 2) == 0);
  b.step(1);
  CHECK((b.read(0) & 2) == 2);
  wr(b, 0, 0x27, 0x2A);  // reset flag B
  CHECK((b.read(0) & 2) == 0);

  // Busy flag after a data write.
  YM2612 w;
  w.write(0, 0x22);
  w.write(1, 0x00);
  CHECK((w.read(0) & 0x80) != 0);
  w.step(40);
  CHECK((w.read(0) & 0x80) == 0);
}

void testChannelsAndSpecialMode() {
  // Channel 5 (second register bank) is independent from channel 2.
  YM2612 ym;
  program(ym, 4, tone());
  key(ym, 4, 0xF);
  run(ym, 4, 200);
  CHECK(std::abs(ym.channelOutput(4)) > 0 || peak(run(ym, 4, 200)) > 8000);
  CHECK(ym.channelOutput(1) == 0);
  CHECK(ym.channelOutput(3) == 0);

  // Special mode: operator 1 takes its pitch from registers A9/AD.
  YM2612 s;
  Voice v;
  v.tl[0] = 0;  // only operator 1 audible
  v.fnum = 2000;
  v.block = 5;  // the channel's own frequency: about 1.6 kHz
  program(s, 2, v);
  wr(s, 0, 0x27, 0x40);
  wr(s, 0, 0xAD, static_cast<uint8_t>((5 << 3) | (1230 >> 8)));
  wr(s, 0, 0xA9, static_cast<uint8_t>(1230 & 0xFF));
  key(s, 2, 0xF);
  CHECK(std::abs(crossings(run(s, 2, 5327)) - 200) <= 3);
  // Back to normal mode: the channel frequency applies.
  wr(s, 0, 0x27, 0x00);
  const int c = crossings(run(s, 2, 5327));
  CHECK(c > 300);
}

void testResamplingAndState() {
  YM2612 ym;
  program(ym, 0, tone());
  key(ym, 0, 0xF);
  ym.step(128142);  // one NTSC frame of 68000 cycles
  CHECK(ym.frameCount() >= 800 && ym.frameCount() <= 802);
  ym.clearSamples();
  ym.setSampleRate(44100);
  ym.step(128142);
  CHECK(ym.frameCount() >= 735 && ym.frameCount() <= 738);
  float mx = 0;
  for (float f : ym.samples()) mx = std::max(mx, std::fabs(f));
  CHECK(mx > 0.2f && mx <= 0.26f);

  // The PAL clock lowers the native rate (52.8 kHz): resampling the same
  // cycles to 48 kHz yields slightly more output samples than NTSC.
  YM2612 pal;
  pal.setPAL(true);
  program(pal, 0, tone());
  key(pal, 0, 0xF);
  pal.step(128142);
  CHECK(pal.frameCount() >= 807 && pal.frameCount() <= 810);

  // State round trip.
  run(ym, 0, 123);
  const YM2612State st = ym.getState();
  const nlohmann::json j = st;
  YM2612 other;
  other.setState(j.get<YM2612State>());
  other.setSampleRate(44100);
  const auto x = run(ym, 0, 300);
  const auto y = run(other, 0, 300);
  CHECK(x == y);
  CHECK(other.getState().egCount == ym.getState().egCount);
}

}  // namespace

int main() {
  testPitchAndLevel();
  testKeyAndEnvelope();
  testAlgorithms();
  testLfo();
  testPanAndDac();
  testTimersAndStatus();
  testChannelsAndSpecialMode();
  testResamplingAndState();
  if (failures == 0) std::printf("ym2612: all checks passed\n");
  return failures == 0 ? 0 : 1;
}

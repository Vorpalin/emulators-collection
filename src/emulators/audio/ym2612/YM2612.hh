#pragma once

#include <array>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <vector>

#include "emulators/bus/megadrive_bus/MegaDriveBus.hh"

/**
 * @file YM2612.hh
 * @brief Yamaha YM2612 (OPN2) FM synthesis chip of the Sega Mega Drive.
 */

/** @brief State of one FM operator ("slot"). */
struct YMOperatorState {
  uint32_t phase = 0;  ///< 20-bit phase accumulator.
  int dt = 0;          ///< Detune (bit 2 = sign).
  int mul = 0;         ///< Frequency multiple.
  int tl = 127;        ///< Total level (0.75 dB steps).
  int ks = 0;          ///< Key scale.
  int ar = 0;          ///< Attack rate.
  int d1r = 0;         ///< First decay rate.
  int d2r = 0;         ///< Second decay rate.
  int sl = 0;          ///< Sustain level.
  int rr = 0;          ///< Release rate.
  bool am = false;     ///< Amplitude modulation by the LFO.
  int eg = 4;          ///< 0 attack, 1 decay, 2 sustain, 3 release, 4 off.
  int volume = 1023;   ///< Envelope attenuation (0 loudest, 1023 silent).
  bool keyOn = false;
};

/** @brief State of one FM channel. */
struct YMChannelState {
  int fnum = 0;       ///< 11-bit frequency number.
  int block = 0;      ///< Octave (0-7).
  int fb = 0;         ///< Operator 1 feedback (0-7).
  int alg = 0;        ///< Algorithm (0-7).
  bool left = true;   ///< Output to the left channel.
  bool right = true;  ///< Output to the right channel.
  int ams = 0;        ///< LFO amplitude modulation sensitivity.
  int pms = 0;        ///< LFO phase modulation sensitivity.
  int out1 = 0;       ///< Previous operator 1 outputs (feedback).
  int out2 = 0;
  int lastOut = 0;  ///< Last channel output (14-bit signed).
};

/** @brief Serializable state of the chip. */
struct YM2612State {
  std::array<std::array<YMOperatorState, 4>, 6> op{};
  std::array<YMChannelState, 6> ch{};
  std::array<int, 3> fnum3{};   ///< Channel 3 per-operator frequency numbers.
  std::array<int, 3> block3{};  ///< ... and blocks (special mode).
  int latch = 0;                ///< High-bits latch of the frequency writes.
  std::array<uint8_t, 2> address{};  ///< Address latches (two register banks).
  bool lfoEnable = false;
  int lfoFreq = 0;
  int lfoCount = 0;
  int lfoStep = 0;
  int timerA = 0;  ///< 10-bit value.
  int timerB = 0;  ///< 8-bit value.
  int countA = 0;  ///< Running counters.
  int countB = 0;
  bool runA = false;
  bool runB = false;
  bool enableA = false;
  bool enableB = false;
  bool flagA = false;
  bool flagB = false;
  int clocksA = 0;  ///< Clocks since the last timer A count.
  int clocksB = 0;
  int ch3Mode = 0;  ///< 0 normal, 1 special (3 frequencies), 2 CSM.
  bool dacEnable = false;
  int dacData = 0x80;
  int egSub = 0;  ///< Samples since the last envelope step (0-2).
  uint32_t egCount = 0;
  int busyClocks = 0;
  int sampleClocks = 0;
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(YMOperatorState, phase, dt, mul, tl, ks, ar,
                                   d1r, d2r, sl, rr, am, eg, volume, keyOn)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(YMChannelState, fnum, block, fb, alg, left,
                                   right, ams, pms, out1, out2, lastOut)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(YM2612State, op, ch, fnum3, block3, latch,
                                   address, lfoEnable, lfoFreq, lfoCount,
                                   lfoStep, timerA, timerB, countA, countB,
                                   runA, runB, enableA, enableB, flagA, flagB,
                                   clocksA, clocksB, ch3Mode, dacEnable,
                                   dacData, egSub, egCount, busyClocks,
                                   sampleClocks)

/**
 * @class YM2612
 * @brief Six FM channels of four operators, eight algorithms, operator 1
 *        feedback, the envelope generator (attack, two decays, release with
 *        key scaling), detune and multiple, the LFO (vibrato and tremolo),
 *        channel 3 special mode, panning, timers A and B, and the 9-bit DAC
 *        that replaces channel 6.
 *
 * The chip is clocked at the 68000 rate (master / 7) and produces one sample
 * every 144 clocks (about 53.3 kHz), resampled linearly to the output rate as
 * interleaved stereo floats.
 *
 * Not emulated: SSG-EG, CSM mode key-on from timer A, the DAC "ladder effect"
 * and the exact LFO/envelope bit-level behaviour. Sine, exponent and
 * envelope-rate tables follow the chip's published structure.
 */
class YM2612 : public MegaDriveFM {
 public:
  YM2612() { reset(); }

  /** @brief Resets all registers (panning on, everything silent). */
  void reset();
  /** @brief Sets the output sample rate in Hz (default 48000). */
  void setSampleRate(int hz) { sampleRate_ = hz > 0 ? hz : 48000; }
  /** @brief Selects the 50 Hz clock (7,600,489 Hz instead of 7,670,454 Hz). */
  void setPAL(bool pal) { clockHz_ = pal ? 7600489.0 : 7670454.0; }

  /** @brief Advances the chip. @param cpuCycles 68000 cycles elapsed. */
  void step(uint32_t cpuCycles);

  /** @brief Write to port 0-3 (address / data of the two register banks). */
  void write(int port, uint8_t value) override;
  /** @brief Status register (every port): flags A/B and the busy bit. */
  uint8_t read(int port) override;

  /** @brief Interleaved stereo samples since clearSamples(). */
  const std::vector<float> &samples() const { return samples_; }
  std::size_t frameCount() const { return samples_.size() / 2; }
  void clearSamples() { samples_.clear(); }

  /** @brief Last 14-bit output of a channel (tests, debugging). */
  int channelOutput(int ch) const {
    return s_.ch[static_cast<std::size_t>(ch)].lastOut;
  }
  /** @brief Envelope attenuation of an operator (0 loudest, 1023 silent). */
  int operatorVolume(int ch, int op) const {
    return s_.op[static_cast<std::size_t>(ch)][static_cast<std::size_t>(op)]
        .volume;
  }

  YM2612State getState() const;
  void setState(const YM2612State &s) { s_ = s; }

 private:
  void writeRegister(int part, uint8_t reg, uint8_t value);
  void writeOperator(int channel, int op, uint8_t reg, uint8_t value);
  void setKey(int channel, uint8_t mask);
  void writeTimerControl(uint8_t value);
  void generate(int &left, int &right);
  void advanceEnvelope(YMOperatorState &o, int kcode);
  int channelOutputFor(int ch, int amAtt, int pmIndex);
  int operatorOutput(YMOperatorState &o, int phaseOffset, int amAtt) const;

  YM2612State s_;
  std::vector<float> samples_;
  int sampleRate_ = 48000;
  double clockHz_ = 7670454.0;
  double outPhase_ = 1.0;
  float prevL_ = 0, prevR_ = 0;
};

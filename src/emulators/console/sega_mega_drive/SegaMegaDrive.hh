#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "emulators/audio/sega_psg/SegaPSG.hh"
#include "emulators/audio/ym2612/YM2612.hh"
#include "emulators/bus/megadrive_bus/MegaDriveBus.hh"
#include "emulators/cartridge/megadrive_cartridge/MegaDriveCartridge.hh"
#include "emulators/console/Console.hh"
#include "emulators/cpu/M68000/M68000.hh"
#include "emulators/cpu/Z80/Z80.hh"
#include "emulators/ppu/megadrive_vdp/MegaDriveVDP.hh"

/**
 * @file SegaMegaDrive.hh
 * @brief Sega Mega Drive / Genesis console.
 */

/** @brief Serializable state of the whole machine. */
struct SegaMegaDriveState {
  M68000State cpu;
  Z80State z80;
  MegaDriveVDPState vdp;
  SegaPSGState psg;
  YM2612State ym;
  MegaDriveBusState bus;
  MegaDriveCartridgeState cart;
  int z80Clocks = 0;  ///< Master clocks not yet turned into Z80 cycles.
  int z80Debt = 0;    ///< Z80 cycles still to run.
  int lastLevel = 0;  ///< Interrupt level seen at the previous instruction.
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(SegaMegaDriveState, cpu, z80, vdp, psg, ym,
                                   bus, cart, z80Clocks, z80Debt, lastLevel)

/**
 * @class SegaMegaDrive
 * @brief Motorola 68000 + Z80 + VDP + YM2612 + PSG machine behind the Console
 *        API.
 *
 * Wiring: the 68000 runs one instruction at a time; the cycles it used (plus
 * the stall of a DMA from memory) advance the VDP, the controller timeouts, the
 * YM2612, PSG and the Z80 (which runs at 15/7 of the 68000 clock rate, only
 * while it is out of reset and the 68000 does not hold its bus). The VDP raises
 * level 6 (frame) and level 4 (line) interrupts on the 68000 and a frame
 * interrupt on the Z80. A frame ends when vertical blank begins.
 *
 * **Keys.** 0 Right, 1 Left, 2 Up, 3 Down, 4 A, 5 B, 6 C, 7 Start, then X, Y,
 * Z and Mode (8-11), which switch pad 1 to the six-button protocol the first
 * time they are used. Only controller 1 is exposed.
 *
 * **Picture.** RGBA, `width()` pixels per row (256 or 320), 224 or 240 lines.
 *
 * **Audio.** The YM2612 (FM) and the PSG, mixed at equal weight and clamped.
 */
class SegaMegaDrive : public Console {
 public:
  static constexpr int kMaxWidth = MegaDriveVDP::kMaxWidth;
  static constexpr int kMaxHeight = MegaDriveVDP::kMaxHeight;

  enum Key : int {
    kRight = 0,
    kLeft = 1,
    kUp = 2,
    kDown = 3,
    kA = 4,
    kB = 5,
    kC = 6,
    kStart = 7,
    kX = 8,
    kY = 9,
    kZ = 10,
    kMode = 11,
  };

  SegaMegaDrive();
  SegaMegaDrive(const SegaMegaDrive &) = delete;
  SegaMegaDrive &operator=(const SegaMegaDrive &) = delete;
  ~SegaMegaDrive() override = default;

  bool loadProgram(const uint8_t *data, std::size_t size) override;
  void reset() override;
  void stepFrame() override;
  bool isHalted() const override { return false; }
  void setKey(int key, bool pressed) override;

  int width() const override { return vdp_.width(); }
  int height() const override { return vdp_.height(); }
  const uint8_t *framebuffer() const override { return framebuffer_.data(); }

  void setAudioSampleRate(int hz) override;
  std::size_t audioFrameCount() const override { return audio_.size() / 2; }
  const float *audioSamples() const override { return audio_.data(); }

  std::string saveState() const override;
  bool loadState(const std::string &json) override;

  bool hasBattery() const override { return loaded_ && cart_.hasBattery(); }
  std::vector<uint8_t> saveRam() const override { return cart_.batteryRam(); }
  bool loadRam(const uint8_t *data, std::size_t size) override {
    return loaded_ && cart_.loadBatteryRam(data, size);
  }
  bool consumeRamDirty() override { return loaded_ && cart_.consumeRamDirty(); }

  /** @brief Last load error (empty if none). */
  const std::string &error() const { return cart_.error(); }
  /** @brief The loaded cartridge (header, region...). */
  const MegaDriveCartridge &cartridge() const { return cart_; }
  /** @brief True with 50 Hz (PAL) timing. */
  bool isPAL() const { return vdp_.isPAL(); }

  /** @brief Runs one 68000 instruction and the chips; returns its cycles. */
  uint32_t step();

 private:
  void renderFrame();

  MegaDriveCartridge cart_;
  MegaDriveVDP vdp_;
  SegaPSG psg_;
  YM2612 ym_;
  MegaDriveBus bus_;
  M68000 cpu_;
  Z80 z80_;

  bool loaded_ = false;
  bool frameReady_ = false;
  int sampleRate_ = 48000;
  int z80Clocks_ = 0;
  int z80Debt_ = 0;
  int lastLevel_ = 0;
  uint16_t pad_ = 0;
  /// RGBA, laid out with the *current* width() as the row pitch.
  std::array<uint8_t, kMaxWidth * kMaxHeight * 4> framebuffer_{};
  std::vector<float> audio_;  ///< Interleaved stereo samples of last frame.
};

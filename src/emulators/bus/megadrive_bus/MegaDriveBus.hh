#pragma once

#include <array>
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>

#include "emulators/audio/sega_psg/SegaPSG.hh"
#include "emulators/cartridge/megadrive_cartridge/MegaDriveCartridge.hh"
#include "emulators/cpu/M68000/M68000Bus.hh"
#include "emulators/cpu/Z80/Z80Bus.hh"
#include "emulators/ppu/megadrive_vdp/MegaDriveVDP.hh"

/**
 * @file MegaDriveBus.hh
 * @brief Memory map, I/O and Z80 arbitration of the Sega Mega Drive.
 */

/** @brief FM sound chip (YM2612) as seen by the buses. */
class MegaDriveFM {
 public:
  virtual ~MegaDriveFM() = default;
  /** @brief Write to port 0-3 (address/data of the two register banks). */
  virtual void write(int port, uint8_t value) = 0;
  /** @brief Read of port 0-3 (the status register on every port). */
  virtual uint8_t read(int port) = 0;
};

/** @brief Serializable state of the bus (RAM, Z80 arbitration, pad latches). */
struct MegaDriveBusState {
  std::array<uint8_t, 0x10000> ram{};  ///< 68000 work RAM.
  std::array<uint8_t, 0x2000> zram{};  ///< Z80 sound RAM.
  uint16_t z80Bank = 0;                ///< Bits 23-15 of the Z80 window.
  bool busRequested = false;           ///< 68000 holds the Z80 bus.
  bool z80Reset = true;                ///< Z80 /RESET asserted.
  std::array<uint8_t, 3> padData{{0x40, 0x40, 0x00}};  ///< Data latches.
  std::array<uint8_t, 3> padCtrl{};                    ///< Direction latches.
  std::array<uint8_t, 3> padPhase{};  ///< 6-button TH edge counter.
  std::array<uint32_t, 3> padIdle{};  ///< 68000 cycles since the last edge.
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(MegaDriveBusState, ram, zram, z80Bank,
                                   busRequested, z80Reset, padData, padCtrl,
                                   padPhase, padIdle)

/**
 * @class MegaDriveBus
 * @brief The 68000 address space and, through z80Bus(), the Z80 one.
 *
 * | 68000 range         | Device                                        |
 * | ------------------- | --------------------------------------------- |
 * | 0x000000-0x3FFFFF   | Cartridge (ROM, battery RAM)                  |
 * | 0xA00000-0xA0FFFF   | Z80 RAM and YM2612 (only while the bus is held)|
 * | 0xA10000-0xA1001F   | Version register, controller ports            |
 * | 0xA11100 / 0xA11200 | Z80 bus request / reset                       |
 * | 0xA130F1-0xA130FF   | Cartridge mapper registers                    |
 * | 0xC00000-0xC0001F   | VDP data, control, H/V counter, PSG           |
 * | 0xE00000-0xFFFFFF   | 64 KiB work RAM, mirrored                     |
 *
 * | Z80 range     | Device                                              |
 * | ------------- | --------------------------------------------------- |
 * | 0x0000-0x3FFF | 8 KiB RAM, mirrored                                 |
 * | 0x4000-0x5FFF | YM2612                                              |
 * | 0x6000        | Bank register (9 bits, written one bit at a time)   |
 * | 0x7F11        | PSG                                                 |
 * | 0x8000-0xFFFF | 32 KiB window onto the 68000 address space          |
 *
 * Byte accesses to the 16-bit VDP ports and to Z80 memory are replicated on
 * both halves of the word, as on the hardware. Unmapped reads return 0xFF.
 * The TMSS is not emulated.
 *
 * Controllers: three-button pads, or six-button pads (extra X, Y, Z, Mode read
 * on the fourth TH cycle, reset after about 1.6 ms of inactivity).
 */
class MegaDriveBus : public M68000Bus {
 public:
  /** @brief Pad button bits (set = pressed). */
  enum Button : uint16_t {
    kUp = 1 << 0,
    kDown = 1 << 1,
    kLeft = 1 << 2,
    kRight = 1 << 3,
    kA = 1 << 4,
    kB = 1 << 5,
    kC = 1 << 6,
    kStart = 1 << 7,
    kX = 1 << 8,
    kY = 1 << 9,
    kZ = 1 << 10,
    kMode = 1 << 11,
  };

  MegaDriveBus(MegaDriveCartridge &cart, MegaDriveVDP &vdp, SegaPSG &psg);

  /** @brief Power-on state: RAM cleared, Z80 held in reset. */
  void reset();
  /** @brief Advances the controller timeouts. @param cpuCycles 68000 cycles. */
  void tick(uint32_t cpuCycles);

  /// @name M68000Bus
  /// @{
  uint8_t readByte(uint32_t address) override;
  uint16_t readWord(uint32_t address) override;
  void writeByte(uint32_t address, uint8_t value) override;
  void writeWord(uint32_t address, uint16_t value) override;
  /// @}

  /** @brief The bus seen by the Z80. */
  Z80Bus &z80Bus() { return z80Side_; }
  /** @brief Plugs the YM2612 (or nullptr). */
  void setFM(MegaDriveFM *fm) { fm_ = fm; }

  /** @brief True while the Z80 runs (out of reset, bus not requested). */
  bool z80Running() const { return !state_.z80Reset && !state_.busRequested; }
  /** @brief True once after /RESET was asserted (the Z80 must be reset). */
  bool consumeZ80ResetEdge() {
    const bool e = resetEdge_;
    resetEdge_ = false;
    return e;
  }

  /** @brief Sets the pressed buttons of controller 0 or 1. */
  void setPad(int pad, uint16_t buttons) {
    pad_[static_cast<std::size_t>(pad & 1)] = buttons;
  }
  /** @brief Selects a six-button (true) or three-button (false) pad. */
  void setSixButton(int pad, bool six) {
    six_[static_cast<std::size_t>(pad & 1)] = six;
  }

  /** @brief Word read used by the VDP DMA (ROM, RAM). */
  uint16_t dmaRead(uint32_t address) { return readWord(address); }

  /** @brief Console version register (region, PAL, no expansion). */
  uint8_t versionRegister() const;

  const MegaDriveBusState &getState() const { return state_; }
  void setState(const MegaDriveBusState &s) { state_ = s; }

 private:
  /// Adapter giving the Z80 its 16-bit view.
  class Z80Side : public Z80Bus {
   public:
    explicit Z80Side(MegaDriveBus &bus) : bus_(bus) {}
    void loadROM(std::string &) override {}
    void reset() override {}
    void tick() override {}
    uint8_t read(uint16_t address) override { return bus_.z80Read(address); }
    void write(uint16_t address, uint8_t value) override {
      bus_.z80Write(address, value);
    }
    uint8_t readPort(uint16_t) override { return 0xFF; }
    void writePort(uint16_t, uint8_t) override {}

   private:
    MegaDriveBus &bus_;
  };

  uint8_t z80Read(uint16_t address);
  void z80Write(uint16_t address, uint8_t value);
  uint8_t readIO(uint32_t reg);
  void writeIO(uint32_t reg, uint8_t value);
  uint8_t readPad(int port) const;
  bool thLevel(int port) const;
  void padChanged(int port, bool thBefore);
  uint16_t readVdp(uint32_t offset);
  void writeVdpWord(uint32_t offset, uint16_t value);
  void writeZ80Control(uint32_t address, uint8_t value, bool high);

  MegaDriveCartridge &cart_;
  MegaDriveVDP &vdp_;
  SegaPSG &psg_;
  MegaDriveFM *fm_ = nullptr;
  MegaDriveBusState state_;
  std::array<uint16_t, 2> pad_{};
  std::array<bool, 2> six_{};
  bool resetEdge_ = false;
  Z80Side z80Side_{*this};
};

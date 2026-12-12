#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <nlohmann/json.hpp>
#include <utility>

/**
 * @file MegaDriveVDP.hh
 * @brief Sega Mega Drive / Genesis video display processor (315-5313, Mode 5).
 */

/**
 * @struct MegaDriveVDPState
 * @brief Serializable state of the VDP (the framebuffer is redrawn every
 *        frame and is not saved).
 */
struct MegaDriveVDPState {
  std::array<uint8_t, 0x10000> vram{};  ///< 64 KiB video RAM.
  std::array<uint16_t, 64> cram{};      ///< 64 9-bit colours.
  std::array<uint16_t, 40> vsram{};     ///< 40 vertical scroll words.
  std::array<uint8_t, 32> reg{};        ///< Registers R0-R23 (+ spare).
  uint32_t address = 0;                 ///< VRAM/CRAM/VSRAM address.
  uint8_t code = 0;                     ///< Access code (CD5-CD0).
  bool commandPending = false;          ///< First command word received.
  bool dmaFillPending = false;          ///< Fill armed, waits for data.
  uint16_t readBuffer = 0;              ///< Last value read from memory.
  bool vintPending = false;             ///< Frame interrupt pending.
  bool hintPending = false;             ///< Line interrupt pending.
  bool vintFlag = false;                ///< Status bit 7.
  bool spriteOverflow = false;          ///< Status bit 6.
  bool spriteCollision = false;         ///< Status bit 5.
  int line = 0;                         ///< Current scanline.
  int lineClocks = 0;                   ///< Master clocks elapsed in the line.
  int hintCounter = 0;                  ///< Line counter (R10 reload).
  int dmaBusyClocks = 0;                ///< Master clocks of DMA still running.
  int z80IrqClocks = 0;                 ///< Master clocks the Z80 /INT stays.
  uint32_t dmaStallClocks = 0;          ///< CPU stall owed to the last DMA.
  bool pal = false;                     ///< 50 Hz timing (313 lines).
};

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(MegaDriveVDPState, vram, cram, vsram, reg,
                                   address, code, commandPending,
                                   dmaFillPending, readBuffer, vintPending,
                                   hintPending, vintFlag, spriteOverflow,
                                   spriteCollision, line, lineClocks,
                                   hintCounter, dmaBusyClocks, z80IrqClocks,
                                   dmaStallClocks, pal)

/**
 * @class MegaDriveVDP
 * @brief Scanline-rendered Mega Drive VDP.
 *
 * Features: planes A and B (32/64/128 cell sizes, full / 8-line / per-line
 * horizontal scroll, full-screen / 2-cell-column vertical scroll), the window
 * plane, sprites (80 per frame, 20 per line in H40, link list, size, flips,
 * x = 0 masking, overflow and collision flags), tile and sprite priority,
 * shadow / highlight mode, H32 / H40 and V28 / V30 modes, VRAM / CRAM / VSRAM
 * access with auto-increment, 68000-to-VDP DMA, VRAM fill and VRAM copy,
 * frame and line interrupts, status register and V/H counters, NTSC and PAL
 * timing.
 *
 * Not emulated: interlace modes, the FIFO and its write latency, mid-line
 * register changes (each line is drawn once, at its end, with the registers
 * of that moment), the exact H counter, and the 128 KiB VRAM mode.
 *
 * Timing is driven in 68000 cycles (one master clock = 1/7 of a cycle); a
 * line lasts 3420 master clocks. Output is RGB555 (0bBBBBBGGGGGRRRRR).
 */
class MegaDriveVDP {
 public:
  static constexpr int kMaxWidth = 320;   ///< Framebuffer width (H40).
  static constexpr int kMaxHeight = 240;  ///< Framebuffer height (V30).
  static constexpr int kClocksPerLine = 3420;

  MegaDriveVDP() { reset(); }

  /** @brief Resets registers, memories and timing (keeps the region). */
  void reset();
  /** @brief Selects 50 Hz (PAL) or 60 Hz (NTSC) timing. */
  void setPAL(bool pal) { s_.pal = pal; }
  /** @brief True with PAL timing. */
  bool isPAL() const { return s_.pal; }

  /**
   * @brief Advances the VDP.
   * @param cpuCycles 68000 clock cycles elapsed.
   */
  void tick(uint32_t cpuCycles);

  /// @name Port interface (0xC00000 data, 0xC00004 control, 0xC00008 HV)
  /// @{
  uint16_t readData();
  void writeData(uint16_t value);
  uint16_t readControl();  ///< Status register (clears the command latch).
  void writeControl(uint16_t value);
  uint16_t readHV() const;
  /// @}

  /** @brief Highest pending 68000 interrupt level (0, 4 or 6). */
  int irqLevel() const;
  /** @brief Called when the CPU takes an interrupt of the given level. */
  void acknowledgeInterrupt(int level);
  /** @brief Frame interrupt line of the Z80 (high for about one line). */
  bool z80Irq() const { return s_.z80IrqClocks > 0; }

  /**
   * @brief 68000 cycles the CPU must wait because of the last DMA transfer
   *        from memory (returned once, then cleared).
   */
  uint32_t takeDmaStall();

  /** @brief Reader used by DMA to fetch words from the 68000 address space. */
  void setDMAReader(std::function<uint16_t(uint32_t)> reader) {
    dmaRead_ = std::move(reader);
  }
  /** @brief Callback invoked once per frame, when VBlank begins. */
  void onFrameReady(std::function<void()> cb) { frameReady_ = std::move(cb); }

  /** @brief 320x240 RGB555 framebuffer (only width() x height() is valid). */
  const std::array<uint16_t, kMaxWidth * kMaxHeight> &framebuffer() const {
    return fb_;
  }
  /** @brief Visible width: 256 (H32) or 320 (H40). */
  int width() const { return (s_.reg[12] & 0x01) != 0 ? 320 : 256; }
  /** @brief Visible height: 224 (V28) or 240 (V30). */
  int height() const { return (s_.reg[1] & 0x08) != 0 ? 240 : 224; }

  /** @brief Current scanline. */
  int currentLine() const { return s_.line; }
  /** @brief Read-only memories (tests, debugging). */
  const std::array<uint8_t, 0x10000> &vram() const { return s_.vram; }
  const std::array<uint16_t, 64> &cram() const { return s_.cram; }
  const std::array<uint16_t, 40> &vsram() const { return s_.vsram; }
  /** @brief Register value (tests). */
  uint8_t reg(int n) const { return s_.reg[static_cast<std::size_t>(n)]; }

  /** @brief Current state as a serializable structure. */
  MegaDriveVDPState getState() const;
  /** @brief Restores a state. */
  void setState(const MegaDriveVDPState &state) { s_ = state; }

 private:
  void writeRegister(int index, uint8_t value);
  void writeMemory(uint16_t value);
  void startDMA();
  void dmaFromMemory(uint32_t length);
  void dmaFill(uint16_t value, uint32_t length);
  void dmaCopy(uint32_t length);
  void writeVramWord(uint32_t addr, uint16_t value);
  void advanceAddress();
  void startLine();
  int activeLines() const { return height(); }
  int totalLines() const { return s_.pal ? 313 : 262; }

  void renderLine(int y);
  void drawPlane(int y, bool planeA, int w, std::array<uint8_t, 320> &out);
  void drawWindow(int y, int w, std::array<uint8_t, 320> &out);
  void drawSprites(int y, int w, std::array<uint8_t, 320> &out);
  uint16_t colorOf(uint8_t paletteIndex, int intensity) const;

  MegaDriveVDPState s_;
  std::array<uint16_t, kMaxWidth * kMaxHeight> fb_{};
  std::function<uint16_t(uint32_t)> dmaRead_;
  std::function<void()> frameReady_;
};

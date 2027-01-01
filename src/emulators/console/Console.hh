#pragma once

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

/**
 * @file Console.hh
 * @brief Platform-independent interface implemented by all supported system
 *        emulators (e.g. Chip8, Atari2600).
 *
 * The interface has no dependency on SDL (or any other platform library):
 * the emulator exposes its video and audio output as plain buffers and
 * receives input through setKey(). The host (SDL frontend, or a web page
 * through WebAssembly) is responsible for display, sound and timing.
 */

/**
 * @brief Semantic role of a video display exposed by a console.
 */
enum class DisplayRole {
  Primary,    ///< Main display used by single-screen systems.
  Secondary,  ///< Secondary display, e.g. the Nintendo DS touch screen.
  Auxiliary   ///< Additional display with no predefined semantic role.
};

/**
 * @brief Describes one independently addressable video display.
 *
 * Pixel data is tightly packed RGBA8888. strideBytes is explicit so a future
 * backend can expose padded rows without changing the display API.
 */
struct DisplayInfo {
  std::size_t id = 0;
  int width = 0;
  int height = 0;
  std::size_t strideBytes = 0;
  DisplayRole role = DisplayRole::Primary;
  bool touchEnabled = false;
};

/**
 * @class Console
 * @brief Abstract base class defining the interface a concrete emulator must
 *        implement so it can be driven by any frontend.
 */
class Console {
 public:
  virtual ~Console() = default;

  /**
   * @brief Load a program/ROM from memory and reset the machine.
   * @param data Pointer to the ROM bytes.
   * @param size Number of bytes.
   * @return false if the ROM is invalid or too large.
   */
  virtual bool loadProgram(const uint8_t* data, std::size_t size) = 0;

  /**
   * @brief Reset the machine to its initial state (the ROM stays loaded).
   */
  virtual void reset() = 0;

  /**
   * @brief Run the emulation for exactly one video frame, then return.
   *        Never blocks. Also produces the audio for that frame.
   */
  virtual void stepFrame() = 0;

  /**
   * @brief True when the program ended (exit opcode, fatal error...).
   */
  virtual bool isHalted() const = 0;

  /**
   * @brief Update the state of a key/button.
   * @param key Emulator-specific key index.
   * @param pressed True when pressed, false when released.
   */
  virtual void setKey(int key, bool pressed) = 0;

  /// Current display width in pixels (may change at runtime).
  virtual int width() const = 0;

  /// Current display height in pixels (may change at runtime).
  virtual int height() const = 0;

  /**
   * @brief RGBA framebuffer (width() * height() * 4 bytes). Valid until the
   *        next call to stepFrame() / reset() / loadProgram().
   */
  virtual const uint8_t* framebuffer() const = 0;

  /**
   * @brief Number of independently addressable video displays.
   *
   * The default preserves the legacy single-framebuffer contract. A
   * multi-display console overrides this and the display accessors below.
   */
  virtual std::size_t displayCount() const { return 1; }

  /**
   * @brief Metadata for a display. Invalid indices return an empty descriptor.
   *
   * The default maps display zero to width()/height() and tightly packed RGBA.
   */
  virtual DisplayInfo displayInfo(std::size_t displayId) const {
    if (displayId != 0) return {};
    const int displayWidth = width();
    const int displayHeight = height();
    if (displayWidth <= 0 || displayHeight <= 0) return {};
    return {0, displayWidth, displayHeight,
            static_cast<std::size_t>(displayWidth) * 4,
            DisplayRole::Primary, false};
  }

  /**
   * @brief RGBA8888 pixels for a display, or nullptr for an invalid index.
   *
   * The default maps display zero to the legacy framebuffer(). The pointer
   * remains valid for the same period as framebuffer().
   */
  virtual const uint8_t* displayFramebuffer(std::size_t displayId) const {
    return displayId == 0 ? framebuffer() : nullptr;
  }

  /**
   * @brief Update pointer/touch contact in native display pixel coordinates.
   *
   * Coordinates are not transformed or clamped by this interface. The host
   * must map its presentation coordinates into the selected display's native
   * pixel space. The default is a no-op for systems without pointer input.
   * A release event should use pressed=false; coordinates may then be ignored.
   */
  virtual void setPointer(std::size_t displayId, int x, int y, bool pressed) {
    (void)displayId;
    (void)x;
    (void)y;
    (void)pressed;
  }

  /**
   * @brief Set the output sample rate. Call before the first stepFrame().
   * @param hz Sample rate in Hz (e.g. 44100 or 48000).
   */
  virtual void setAudioSampleRate(int hz) = 0;

  /**
   * @brief Number of stereo frames produced by the last stepFrame().
   */
  virtual std::size_t audioFrameCount() const = 0;

  /**
   * @brief Interleaved stereo samples (L,R,L,R...) in [-1, 1], with
   *        audioFrameCount() * 2 floats. Valid until the next stepFrame().
   */
  virtual const float* audioSamples() const = 0;

  /**
   * @brief Save the current state of the emulator to a stream.
   * @return A string containing the serialized state.
   */
  virtual std::string saveState() const = 0;

  /**
   * @brief Load the state of the emulator from a stream.
   * @param json A string containing the serialized state.
   * @return true if the state was successfully loaded, false otherwise.
   */
  virtual bool loadState(const std::string& json) = 0;

  /// @name Battery-backed cartridge RAM ("in-game saves")
  /// Systems whose cartridge has a battery (Game Boy, NES) expose that RAM so
  /// a front-end can persist it. The default implementation has no battery.
  /// @{

  /// True if the loaded cartridge keeps its RAM with a battery.
  virtual bool hasBattery() const { return false; }

  /// Copy of the battery RAM (raw bytes, same layout as a `.sav` file).
  virtual std::vector<uint8_t> saveRam() const { return {}; }

  /// Restores battery RAM. Call after loadProgram(); the size must match.
  virtual bool loadRam(const uint8_t* data, std::size_t size) {
    (void)data;
    (void)size;
    return false;
  }

  /// True if the program changed the battery RAM since the last call
  /// (that is how a front-end notices that the game has saved).
  virtual bool consumeRamDirty() { return false; }
  /// @}
};

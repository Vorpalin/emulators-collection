#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>

class NDSBus;

/**
 * @brief High-level replacement for the ARM9 and ARM7 BIOS.
 *
 * Installs small stand-in images providing the IRQ trampolines and services
 * the common SWI calls in C++, so games can boot without BIOS dumps.
 */
class NDSHleBios {
 public:
  /// Registers and memory of the processor making the call.
  struct Cpu {
    std::function<uint32_t(unsigned)> reg;
    std::function<void(unsigned, uint32_t)> setReg;
    std::function<uint8_t(uint32_t)> read8;
    std::function<uint16_t(uint32_t)> read16;
    std::function<uint32_t(uint32_t)> read32;
    std::function<void(uint32_t, uint16_t)> write16;
    std::function<void(uint32_t, uint32_t)> write32;
    std::function<void(uint32_t, uint8_t)> write8;
    std::function<uint32_t()> interruptFlagsAddress;
    std::function<void()> enableInterrupts;
    std::function<void()> repeatCall;
  };

  struct State {
    bool halted = false;
    bool waiting = false;
    std::array<uint32_t, 32> calls{};
  };

  /// Fill whichever BIOS slot is empty with a stand-in image.
  static void install(NDSBus& bus);
  /// True when the ARM9 or ARM7 BIOS slot holds a stand-in.
  static bool installed(const NDSBus& bus);
  /// Service one SWI. Unknown numbers are counted and ignored.
  static void call(uint32_t number, const Cpu& cpu, State& state);
};

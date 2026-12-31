#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

class ARM7TDMI;
class GBABus;

/**
 * High-level replacement for the parts of the GBA BIOS that games depend on.
 * No original firmware is included: the IRQ dispatcher is the documented
 * handful of instructions and every SWI is reimplemented in C++.
 */
class GBABios {
 public:
  static constexpr std::size_t kSize = 0x4000;

  explicit GBABios(GBABus& bus) : bus_(bus) {}

  static void installStub(std::array<uint8_t, kSize>& rom);
  // Puts the CPU in the state the BIOS leaves it in before jumping to the ROM.
  static void directBoot(ARM7TDMI& cpu);

  // Returns false for calls that are not implemented.
  bool softwareInterrupt(uint32_t number);

 private:
  void waitForInterrupt(bool discardOld, uint16_t mask);
  void divide(int32_t numerator, int32_t denominator);
  void cpuSet(bool fast);
  void bgAffineSet();
  void objAffineSet();
  void bitUnpack();
  void lz77(unsigned width);
  void runLength(unsigned width);
  void differenceFilter(unsigned outputWidth);
  void huffman();
  void soundDriverMain();
  void musicPlayerMain();
  void registerMusicPlayer(uint32_t player);
  void soundDriverInit(uint32_t soundArea);
  void soundDriverMode(uint32_t mode);
  void soundDriverVSync(bool enabled);
  void soundChannelClear();
  void writeBlock(uint32_t destination, const uint8_t* data, std::size_t size,
                  unsigned width);

  GBABus& bus_;
  std::array<uint32_t, 16> musicPlayers_{};
};

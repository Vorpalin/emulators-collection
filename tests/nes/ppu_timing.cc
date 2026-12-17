// Regression coverage for the NES CPU/PPU clock relationship.
// The PPU must advance three dots for every elapsed 2A03 CPU cycle.
#include <cassert>
#include <cstdint>
#include <vector>

#include "emulators/bus/nes_bus/NesBus.hh"

namespace {

std::vector<uint8_t> makeNrom() {
  constexpr std::size_t kHeader = 16;
  constexpr std::size_t kPrgSize = 0x4000;
  constexpr std::size_t kChrSize = 0x2000;
  std::vector<uint8_t> rom(kHeader + kPrgSize + kChrSize, 0);

  rom[0] = 'N';
  rom[1] = 'E';
  rom[2] = 'S';
  rom[3] = 0x1A;
  rom[4] = 1;  // One 16 KiB PRG bank.
  rom[5] = 1;  // One 8 KiB CHR bank.

  // A stream of NOPs keeps the CPU deterministic while the PPU advances.
  for (std::size_t i = 0; i < kPrgSize; ++i) rom[kHeader + i] = 0xEA;

  // Reset vector points to $8000 (the beginning of the PRG bank).
  rom[kHeader + 0x3FFC] = 0x00;
  rom[kHeader + 0x3FFD] = 0x80;
  return rom;
}

void testPpuAdvancesThreeDotsPerCpuCycle() {
  const auto rom = makeNrom();
  NesBus bus;
  assert(bus.loadROM(rom.data(), rom.size()));

  for (int instruction = 0; instruction < 8; ++instruction) {
    const auto before = bus.getState().ppu.dot_counter;
    const uint32_t cycles = bus.step();
    const auto after = bus.getState().ppu.dot_counter;

    assert(cycles == 2);  // NOP
    assert(after - before == static_cast<uint64_t>(cycles) * 3);
  }
}

void testClockPhaseSurvivesSaveState() {
  const auto rom = makeNrom();
  NesBus bus;
  assert(bus.loadROM(rom.data(), rom.size()));
  bus.step();

  const auto saved = bus.getState();
  bus.step();
  const auto expected = bus.getState().ppu.dot_counter;

  bus.setState(saved);
  bus.step();
  assert(bus.getState().ppu.dot_counter == expected);
}

}  // namespace

int main() {
  testPpuAdvancesThreeDotsPerCpuCycle();
  testClockPhaseSurvivesSaveState();
  return 0;
}

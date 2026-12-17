// Regression coverage for the LR35902 instruction machine-cycle totals.
#include <array>
#include <cassert>
#include <cstdint>
#include <vector>

#include "emulators/bus/game_boy_bus/GameBoyBus.hh"

namespace {
std::vector<uint8_t> makeRom() {
  std::vector<uint8_t> rom(0x8000, 0x00);
  constexpr std::array<uint8_t, 13> program = {
      0x00,        // NOP       - 1 M-cycle
      0x06, 0x12,  // LD B,d8   - 2 M-cycles
      0x0E, 0x34,  // LD C,d8   - 2 M-cycles
      0x03,        // INC BC    - 2 M-cycles
      0x77,        // LD (HL),A - 2 M-cycles
      0x7E,        // LD A,(HL) - 2 M-cycles
      0x18, 0x00,  // JR +0     - 3 M-cycles
      0x00,        // NOP       - 1 M-cycle
  };
  for (std::size_t i = 0; i < program.size(); ++i) rom[0x100 + i] = program[i];
  rom[0x147] = 0x00;
  rom[0x148] = 0x00;
  rom[0x149] = 0x00;
  return rom;
}
}  // namespace

int main() {
  const auto rom = makeRom();
  GameBoyBus bus;
  assert(bus.loadROM(rom.data(), rom.size()));

  // The bus reports elapsed DMG T-cycles. One M-cycle is four T-cycles.
  assert(bus.step() == 4);   // NOP
  assert(bus.step() == 8);   // LD B,d8
  assert(bus.step() == 8);   // LD C,d8
  assert(bus.step() == 8);   // INC BC
  assert(bus.step() == 8);   // LD (HL),A
  assert(bus.step() == 8);   // LD A,(HL)
  assert(bus.step() == 12);  // JR, taken
  assert(bus.step() == 4);   // NOP at the branch target
  return 0;
}

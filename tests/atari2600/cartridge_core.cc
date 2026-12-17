#include <cassert>
#include <cstdint>
#include <vector>

#include "emulators/cartridge/atari2600_cartridge/Atari2600Cartridge.hh"

namespace {

void testTwoKiBMirroring() {
  Atari2600Cartridge cart;
  std::vector<uint8_t> rom(0x800);
  for (std::size_t i = 0; i < rom.size(); ++i)
    rom[i] = static_cast<uint8_t>((i * 13u) & 0xFFu);
  assert(cart.loadROM(rom.data(), rom.size()));
  assert(cart.read(0x0000) == rom[0]);
  assert(cart.read(0x0800) == rom[0]);
  assert(cart.read(0x0FFF) == rom[0x7FF]);
}

void testFourKiBDirectMapping() {
  Atari2600Cartridge cart;
  std::vector<uint8_t> rom(0x1000);
  for (std::size_t i = 0; i < rom.size(); ++i)
    rom[i] = static_cast<uint8_t>((i * 7u) & 0xFFu);
  assert(cart.loadROM(rom.data(), rom.size()));
  assert(cart.read(0x0000) == rom[0]);
  assert(cart.read(0x0FFF) == rom[0xFFF]);
}

void testF8BankSwitchAndState() {
  Atari2600Cartridge cart;
  std::vector<uint8_t> rom(0x2000, 0);
  std::fill(rom.begin(), rom.begin() + 0x1000, 0x10);
  std::fill(rom.begin() + 0x1000, rom.end(), 0x20);
  assert(cart.loadROM(rom.data(), rom.size()));
  assert(cart.read(0x0000) == 0x20);  // Bank 1 is selected after reset.

  cart.write(0x0FF8, 0);
  assert(cart.read(0x0000) == 0x10);
  const auto saved = cart.getState();
  cart.write(0x0FF9, 0);
  assert(cart.read(0x0000) == 0x20);
  cart.setState(saved);
  assert(cart.read(0x0000) == 0x10);
  cart.reset();
  assert(cart.read(0x0000) == 0x20);
}

void testInvalidImagesKeepPreviousCartridge() {
  Atari2600Cartridge cart;
  const std::vector<uint8_t> valid(0x1000, 0x5A);
  assert(cart.loadROM(valid.data(), valid.size()));
  const std::vector<uint8_t> oversized(0x2001, 0);
  assert(!cart.loadROM(oversized.data(), oversized.size()));
  assert(cart.read(0x0000) == 0x5A);
  assert(!cart.loadROM(nullptr, 0));
  assert(cart.read(0x0000) == 0x5A);
}

}  // namespace

int main() {
  testTwoKiBMirroring();
  testFourKiBDirectMapping();
  testF8BankSwitchAndState();
  testInvalidImagesKeepPreviousCartridge();
  return 0;
}

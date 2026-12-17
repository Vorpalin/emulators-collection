// Synthetic PPU NMI edge regressions; no external ROM is required.
#include <cassert>

#include "emulators/cartridge/nes_cartridge/NesCartridge.hh"
#include "emulators/ppu/PPU2C02/PPU2C02.hh"

namespace {
void advanceToVblank(PPU2C02& ppu) {
  while (ppu.getState().scanline != 241 || ppu.getState().dot != 1) {
    ppu.step();
  }
}
}  // namespace

int main() {
  NesCartridge cartridge;
  PPU2C02 ppu(&cartridge);

  // Enabling NMI before vblank must produce one edge when vblank begins.
  ppu.writeRegister(0x2000, 0x80);
  advanceToVblank(ppu);
  ppu.step();
  assert(ppu.pollNmi());
  assert(!ppu.pollNmi());

  // Reading PPUSTATUS clears vblank and lowers the NMI line.
  assert((ppu.readRegister(0x2002) & 0x80) != 0);
  assert((ppu.readRegister(0x2002) & 0x80) == 0);

  // If NMI is disabled at vblank entry, enabling it while vblank is already
  // active creates the rising edge and must request an NMI exactly once.
  ppu.reset();
  advanceToVblank(ppu);
  ppu.step();
  assert(!ppu.pollNmi());
  ppu.writeRegister(0x2000, 0x80);
  assert(ppu.pollNmi());
  assert(!ppu.pollNmi());

  // Clearing vblank before enabling NMI must not create a spurious edge.
  ppu.reset();
  advanceToVblank(ppu);
  ppu.step();
  ppu.readRegister(0x2002);
  ppu.writeRegister(0x2000, 0x80);
  assert(!ppu.pollNmi());
  return 0;
}

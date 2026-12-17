// Synthetic MMC3 IRQ counter tests; no external ROM is required.
#include <cassert>
#include <cstdint>
#include <vector>

#include "emulators/cartridge/nes_cartridge/NesCartridge.hh"

namespace {
std::vector<uint8_t> makeMmc3Rom() {
  constexpr std::size_t kHeader = 16;
  constexpr std::size_t kPrg = 2 * 0x4000;
  constexpr std::size_t kChr = 0x2000;
  std::vector<uint8_t> rom(kHeader + kPrg + kChr, 0);
  rom[0] = 'N';
  rom[1] = 'E';
  rom[2] = 'S';
  rom[3] = 0x1A;
  rom[4] = 2;
  rom[5] = 1;
  rom[6] = 0x40;  // Mapper 4, horizontal mirroring.
  return rom;
}
}  // namespace

int main() {
  const auto image = makeMmc3Rom();
  NesCartridge cartridge;
  assert(cartridge.load(image.data(), image.size()));
  assert(cartridge.mapperId() == 4);

  // Latch=1: the first qualified edge reloads the counter, the next edge
  // decrements it to zero and asserts IRQ when enabled.
  cartridge.cpuWrite(0xC000, 1);
  cartridge.cpuWrite(0xC001, 0);
  cartridge.cpuWrite(0xE001, 0);
  assert(!cartridge.irqPending());
  cartridge.onScanline();
  assert(!cartridge.irqPending());
  cartridge.onScanline();
  assert(cartridge.irqPending());

  // Writing $E000 disables and acknowledges the mapper IRQ.
  cartridge.cpuWrite(0xE000, 0);
  assert(!cartridge.irqPending());

  // A reload request is honored on the next edge even after the counter has
  // reached zero; IRQ remains masked until re-enabled. Re-enabling with a\n  //
  // pending reload requires two subsequent edges before the counter reaches
  // zero.
  cartridge.cpuWrite(0xC000, 2);
  cartridge.cpuWrite(0xC001, 0);
  cartridge.onScanline();
  assert(!cartridge.irqPending());
  cartridge.onScanline();
  assert(!cartridge.irqPending());
  cartridge.onScanline();
  assert(!cartridge.irqPending());
  cartridge.cpuWrite(0xE001, 0);
  cartridge.cpuWrite(0xC001, 0);
  cartridge.onScanline();
  assert(!cartridge.irqPending());
  cartridge.onScanline();
  assert(!cartridge.irqPending());
  cartridge.onScanline();
  assert(cartridge.irqPending());
  return 0;
}

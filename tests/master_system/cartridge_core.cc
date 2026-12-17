#include <cassert>
#include <cstdint>
#include <vector>

#include "emulators/cartridge/sega_cartridge/SegaCartridge.hh"

namespace {

std::vector<uint8_t> pagedRom(std::size_t pages) {
  std::vector<uint8_t> rom(pages * SegaCartridge::kPageSize);
  for (std::size_t page = 0; page < pages; ++page)
    for (std::size_t i = 0; i < SegaCartridge::kPageSize; ++i)
      rom[page * SegaCartridge::kPageSize + i] = static_cast<uint8_t>(page + 1);
  return rom;
}

void testSegaMapperSlots() {
  SegaCartridge cart;
  const auto rom = pagedRom(4);
  assert(cart.load(rom.data(), rom.size()));
  assert(cart.mapper() == SegaCartridge::Mapper::Sega);
  assert(cart.read(0x0000) == 1);
  assert(cart.read(0x4000) == 2);
  assert(cart.read(0x8000) == 3);

  cart.writeMapper(0xFFFD, 3);
  cart.writeMapper(0xFFFE, 0);
  cart.writeMapper(0xFFFF, 1);
  assert(cart.read(0x0000) == 1);  // The first 1 KiB remains fixed.
  assert(cart.read(0x0400) == 4);
  assert(cart.read(0x4000) == 1);
  assert(cart.read(0x8000) == 2);
}

void testCartridgeRamAndState() {
  SegaCartridge cart;
  const auto rom = pagedRom(3);
  assert(cart.load(rom.data(), rom.size()));
  cart.writeMapper(0xFFFC, 0x08);
  assert(cart.read(0x8000) == 0);
  assert(!cart.consumeRamDirty());
  cart.write(0x8000, 0xA5);
  assert(cart.read(0x8000) == 0xA5);
  assert(cart.consumeRamDirty());
  assert(!cart.consumeRamDirty());

  const auto saved = cart.getState();
  cart.write(0x8000, 0x3C);
  cart.setState(saved);
  assert(cart.read(0x8000) == 0xA5);
}

void testCopierHeaderAndPartialPage() {
  SegaCartridge cart;
  std::vector<uint8_t> copierImage(512 + 0x4000, 0x6B);
  assert(cart.load(copierImage.data(), copierImage.size()));
  assert(cart.pageCount() == 1);
  assert(cart.read(0x0000) == 0x6B);

  const std::vector<uint8_t> partialPage(0x4000 + 17, 0x7C);
  assert(cart.load(partialPage.data(), partialPage.size()));
  assert(cart.pageCount() == 2);
  assert(cart.read(0x0000) == 0x7C);
  assert(cart.read(0x4000) == 0x7C);
}

}  // namespace

int main() {
  testSegaMapperSlots();
  testCartridgeRamAndState();
  testCopierHeaderAndPartialPage();
  return 0;
}

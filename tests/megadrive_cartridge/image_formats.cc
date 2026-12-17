#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

#include "emulators/cartridge/megadrive_cartridge/MegaDriveCartridge.hh"

namespace {

void testSmdDeinterleaving() {
  std::vector<uint8_t> image(512 + 0x4000, 0);
  image[8] = 0xAA;
  image[9] = 0xBB;
  for (std::size_t i = 0; i < 0x2000; ++i) {
    image[512 + i] = 0x11;
    image[512 + 0x2000 + i] = 0x22;
  }

  MegaDriveCartridge cart;
  assert(cart.load(image.data(), image.size()));
  assert(cart.readByte(0) == 0x22);
  assert(cart.readByte(1) == 0x11);
  assert(cart.readByte(2) == 0x22);
  assert(cart.readByte(3) == 0x11);
}

void testRawCopierHeaderRemoval() {
  std::vector<uint8_t> image(512 + 0x400, 0x5A);
  std::memcpy(image.data() + 512 + 0x100, "SEGA MEGA DRIVE ", 16);

  MegaDriveCartridge cart;
  assert(cart.load(image.data(), image.size()));
  assert(cart.readByte(0) == 0x5A);
  assert(cart.header().system == "SEGA MEGA DRIVE");
}

void testOversizedImageRejected() {
  MegaDriveCartridge cart;
  std::vector<uint8_t> image(MegaDriveCartridge::kMaxSize + 1, 0);
  assert(!cart.load(image.data(), image.size()));
  assert(!cart.error().empty());
}

}  // namespace

int main() {
  testSmdDeinterleaving();
  testRawCopierHeaderRemoval();
  testOversizedImageRejected();
  return 0;
}

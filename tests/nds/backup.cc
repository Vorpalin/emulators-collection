#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "emulators/console/nds/NDSConsole.hh"

namespace {

constexpr auto kArm9 = NDSBus::Cpu::Arm9;

// Send one SPI command with chip select held until its last byte.
std::vector<uint8_t> command(NDSBus& bus, std::initializer_list<int> bytes) {
  std::vector<uint8_t> response;
  std::size_t left = bytes.size();
  for (const int byte : bytes) {
    bus.write16(kArm9, 0x040001A0u, --left != 0 ? 0xA040u : 0xA000u);
    bus.write16(kArm9, 0x040001A2u, static_cast<uint16_t>(byte));
    response.push_back(bus.read8(kArm9, 0x040001A2u));
  }
  return response;
}

}  // namespace

int main() {
  NDSConsole console;
  NDSBus& bus = console.bus();
  assert(console.saveRam().size() == 64u * 1024u);

  // EEPROM writes need the write-enable latch.
  command(bus, {0x02, 0x00, 0x10, 0x42});
  assert(!console.consumeRamDirty());
  command(bus, {0x06});
  assert(command(bus, {0x05, 0x00})[1] == 0x02u);
  command(bus, {0x02, 0x00, 0x10, 0x42, 0x43});
  assert(console.consumeRamDirty());
  assert(!console.consumeRamDirty());
  assert(command(bus, {0x05, 0x00})[1] == 0x00u);
  const auto read = command(bus, {0x03, 0x00, 0x10, 0, 0});
  assert(read[3] == 0x42u && read[4] == 0x43u);

  // Data survives a console reset and round-trips through a .sav image.
  const auto save = console.saveRam();
  console.reset();
  assert(console.saveRam() == save);
  assert(console.loadRam(save.data(), save.size()));
  assert(!console.loadRam(save.data(), 100u));

  // A 512 B image selects one-byte addressing; 0x0A reaches the upper half.
  const std::vector<uint8_t> small(512u, 0xFFu);
  assert(console.loadRam(small.data(), small.size()));
  command(bus, {0x06});
  command(bus, {0x0A, 0x01, 0x55});
  assert(console.saveRam()[0x101] == 0x55u);
  assert(command(bus, {0x0B, 0x01, 0})[2] == 0x55u);

  // FLASH: identification, page write, program and erase.
  const std::vector<uint8_t> flash(256u * 1024u, 0xFFu);
  assert(console.loadRam(flash.data(), flash.size()));
  const auto id = command(bus, {0x9F, 0, 0, 0});
  assert(id[1] == 0x20u && id[2] == 0x40u && id[3] == 0x12u);
  command(bus, {0x06});
  command(bus, {0x0A, 0x01, 0x00, 0x00, 0xF0});
  command(bus, {0x06});
  command(bus, {0x02, 0x01, 0x00, 0x00, 0x3C});
  assert(console.saveRam()[0x10000] == 0x30u);
  command(bus, {0x06});
  command(bus, {0xD8, 0x01, 0x00, 0x00});
  assert(console.saveRam()[0x10000] == 0xFFu);
  return 0;
}

#include <cassert>
#include <cstdint>

#include "emulators/bus/nds_bus/NDSBus.hh"
#include "emulators/firmware/nds_firmware/NDSFirmware.hh"

namespace {

constexpr uint16_t kFirmwareHold = 0x8900u;  // Enabled, device 1, CS held.

uint8_t exchange(NDSBus& bus, uint8_t value) {
  bus.write8(NDSBus::Cpu::Arm7, 0x040001C2u, value);
  return bus.read8(NDSBus::Cpu::Arm7, 0x040001C2u);
}

void readCommand(NDSBus& bus, uint32_t address) {
  bus.write16(NDSBus::Cpu::Arm7, 0x040001C0u, kFirmwareHold);
  exchange(bus, 0x03u);
  exchange(bus, static_cast<uint8_t>(address >> 16u));
  exchange(bus, static_cast<uint8_t>(address >> 8u));
  exchange(bus, static_cast<uint8_t>(address));
}

void release(NDSBus& bus) {
  bus.write16(NDSBus::Cpu::Arm7, 0x040001C0u, 0x8100u);
  exchange(bus, 0u);
}

}  // namespace

int main() {
  NDSBus bus;

  // The header points to the user settings, in units of 8 bytes.
  readCommand(bus, 0x20u);
  const unsigned low = exchange(bus, 0u);
  const unsigned high = exchange(bus, 0u);
  assert((low | high << 8u) * 8u == NDSFirmware::kUserSettings);
  release(bus);

  // Releasing chip select lets the next command start over.
  readCommand(bus, NDSFirmware::kUserSettings);
  assert(exchange(bus, 0u) == 5u);
  release(bus);

  bus.write16(NDSBus::Cpu::Arm7, 0x040001C0u, kFirmwareHold);
  exchange(bus, 0x9Fu);
  assert(exchange(bus, 0u) == 0x20u);
  release(bus);

  // The stored checksum matches the CRC16 games verify.
  const NDSFirmware firmware;
  const uint8_t* settings =
      firmware.image().data() + NDSFirmware::kUserSettings;
  uint16_t crc = 0xFFFFu;
  for (unsigned i = 0; i < 0x70u; ++i) {
    crc = static_cast<uint16_t>(crc ^ settings[i]);
    for (unsigned bit = 0; bit < 8u; ++bit)
      crc = static_cast<uint16_t>((crc >> 1u) ^ ((crc & 1u) ? 0xA001u : 0u));
  }
  assert(crc == (settings[0x72u] | settings[0x73u] << 8u));
  return 0;
}

#include "emulators/bus/nds_bus/NDSBus.hh"

#include <array>
#include <cassert>
#include <cstdint>

int main() {
  NDSBus bus;
  constexpr std::array<uint8_t, 8> rom{
      0x10u, 0x32u, 0x54u, 0x76u, 0x98u, 0xBAu, 0xDCu, 0xFEu};

  assert(!bus.loadCartridgeRom(nullptr, rom.size()));
  assert(!bus.loadCartridgeRom(rom.data(), 0u));
  assert(bus.cartridgeRomSize() == 0u);
  assert(bus.loadCartridgeRom(rom.data(), rom.size()));
  assert(bus.cartridgeRomSize() == rom.size());

  constexpr std::array<NDSBus::Cpu, 2> cpus{
      NDSBus::Cpu::Arm9, NDSBus::Cpu::Arm7};
  for (const auto cpu : cpus) {
    assert(bus.read8(cpu, 0x08000000u) == 0x10u);
    assert(bus.read16(cpu, 0x08000000u) == 0x3210u);
    assert(bus.read32(cpu, 0x08000000u) == 0x76543210u);
    assert(bus.read32(cpu, 0x08000004u) == 0xFEDCBA98u);
    assert(bus.read8(cpu, 0x08000008u) == 0xFFu);
    assert(bus.read8(cpu, 0x09FFFFFFu) == 0xFFu);
    bus.write8(cpu, 0x08000000u, 0xFFu);
    bus.write32(cpu, 0x08000004u, 0u);
    assert(bus.read32(cpu, 0x08000000u) == 0x76543210u);
  }

  // Slot-1 command 0xB7 starts a 0x200-byte read through CARD_DATA and
  // announces data readiness so the console can trigger Game Card DMA.
  unsigned cardReadyEvents = 0u;
  bus.setGameCardReadCallback([&cardReadyEvents] { ++cardReadyEvents; });
  bus.write8(NDSBus::Cpu::Arm9, 0x040001A8u, 0xB7u);
  bus.write8(NDSBus::Cpu::Arm9, 0x040001A9u, 0u);
  bus.write8(NDSBus::Cpu::Arm9, 0x040001AAu, 0u);
  bus.write8(NDSBus::Cpu::Arm9, 0x040001ABu, 0u);
  bus.write8(NDSBus::Cpu::Arm9, 0x040001ACu, 0u);
  bus.write32(NDSBus::Cpu::Arm9, 0x040001A4u, 0x81000000u);
  assert(cardReadyEvents == 1u);
  assert((bus.read32(NDSBus::Cpu::Arm9, 0x040001A4u) & 0x80800000u) ==
         0x80800000u);
  assert(bus.read32(NDSBus::Cpu::Arm9, 0x04100010u) == 0x76543210u);
  assert(bus.read32(NDSBus::Cpu::Arm9, 0x04100010u) == 0xFEDCBA98u);
  for (unsigned word = 0u; word < 126u; ++word)
    (void)bus.read32(NDSBus::Cpu::Arm9, 0x04100010u);
  assert((bus.read32(NDSBus::Cpu::Arm9, 0x040001A4u) & 0x80800000u) == 0u);
  assert(bus.read32(NDSBus::Cpu::Arm9, 0x04100010u) == 0xFFFFFFFFu);

  // 0xB8 returns the chip ID as a single word (block size code 7).
  bus.write8(NDSBus::Cpu::Arm9, 0x040001A8u, 0xB8u);
  bus.write32(NDSBus::Cpu::Arm9, 0x040001A4u, 0x87000000u);
  assert(bus.read32(NDSBus::Cpu::Arm9, 0x04100010u) ==
         NDSBus::kCartridgeChipId);
  assert((bus.read32(NDSBus::Cpu::Arm9, 0x040001A4u) & 0x80800000u) == 0u);

  // 0x00 reads the header; unsupported commands read as open bus.
  bus.write8(NDSBus::Cpu::Arm9, 0x040001A8u, 0x00u);
  bus.write32(NDSBus::Cpu::Arm9, 0x040001A4u, 0x81000000u);
  assert(bus.read32(NDSBus::Cpu::Arm9, 0x04100010u) == 0x76543210u);
  bus.write8(NDSBus::Cpu::Arm9, 0x040001A8u, 0x9Fu);
  bus.write32(NDSBus::Cpu::Arm9, 0x040001A4u, 0x81000000u);
  assert(bus.read32(NDSBus::Cpu::Arm9, 0x04100010u) == 0xFFFFFFFFu);

  // Commercial DS titles commonly exceed the old 32 MiB implementation limit.
  // The full cartridge image is retained for CARD_DATA reads even though the
  // directly mapped CPU ROM aperture is only 32 MiB.
  NDSBus largeCartridgeBus;
  std::vector<uint8_t> largeRom(32u * 1024u * 1024u + 1u, 0xA5u);
  assert(largeCartridgeBus.loadCartridgeRom(largeRom.data(), largeRom.size()));
  assert(largeCartridgeBus.cartridgeRomSize() == largeRom.size());

  bus.reset();
  assert(bus.cartridgeRomSize() == rom.size());
  assert(bus.read32(NDSBus::Cpu::Arm9, 0x08000000u) == 0x76543210u);
}

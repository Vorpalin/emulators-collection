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

  bus.reset();
  assert(bus.cartridgeRomSize() == rom.size());
  assert(bus.read32(NDSBus::Cpu::Arm9, 0x08000000u) == 0x76543210u);
}

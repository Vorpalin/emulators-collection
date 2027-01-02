#include "emulators/bus/nds_bus/NDSBus.hh"

#include <array>
#include <cassert>
#include <cstdint>

int main() {
  NDSBus bus;
  std::array<uint8_t, 32u * 1024u> arm9Bios{};
  std::array<uint8_t, 16u * 1024u> arm7Bios{};
  arm9Bios[0] = 0xA9u;
  arm9Bios[1] = 0x19u;
  arm9Bios.back() = 0x9Fu;
  arm7Bios[0] = 0xA7u;
  arm7Bios[1] = 0x17u;
  arm7Bios.back() = 0x7Fu;

  assert(!bus.loadBios(NDSBus::Cpu::Arm9, arm9Bios.data(),
                       arm9Bios.size() - 1u));
  assert(!bus.loadBios(NDSBus::Cpu::Arm7, arm7Bios.data(),
                       arm7Bios.size() - 1u));
  assert(bus.loadBios(NDSBus::Cpu::Arm9, arm9Bios.data(),
                      arm9Bios.size()));
  assert(bus.loadBios(NDSBus::Cpu::Arm7, arm7Bios.data(),
                      arm7Bios.size()));
  assert(bus.biosSize(NDSBus::Cpu::Arm9) == arm9Bios.size());
  assert(bus.biosSize(NDSBus::Cpu::Arm7) == arm7Bios.size());

  assert(bus.read16(NDSBus::Cpu::Arm7, 0x00000000u) == 0x17A7u);
  assert(bus.read8(NDSBus::Cpu::Arm7, 0x00003FFFu) == 0x7Fu);
  assert(bus.read8(NDSBus::Cpu::Arm9, 0x00000000u) == 0xFFu);
  assert(bus.read16(NDSBus::Cpu::Arm9, 0xFFFF0000u) == 0x19A9u);
  assert(bus.read8(NDSBus::Cpu::Arm9, 0xFFFF7FFFu) == 0x9Fu);
  assert(bus.read8(NDSBus::Cpu::Arm7, 0xFFFF0000u) == 0xFFu);

  bus.write8(NDSBus::Cpu::Arm9, 0xFFFF0000u, 0u);
  bus.write8(NDSBus::Cpu::Arm7, 0x00000000u, 0u);
  assert(bus.read8(NDSBus::Cpu::Arm9, 0xFFFF0000u) == 0xA9u);
  assert(bus.read8(NDSBus::Cpu::Arm7, 0x00000000u) == 0xA7u);

  bus.reset();
  assert(bus.read8(NDSBus::Cpu::Arm9, 0xFFFF0000u) == 0xA9u);
  assert(bus.read8(NDSBus::Cpu::Arm7, 0x00000000u) == 0xA7u);
}

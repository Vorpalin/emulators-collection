#include "emulators/bus/nds_bus/NDSBus.hh"

#include <cassert>
#include <cstdint>

int main() {
  NDSBus bus;
  for (const auto cpu : {NDSBus::Cpu::Arm9, NDSBus::Cpu::Arm7}) {
    assert(bus.read16(cpu, 0x04000130u) == 0x03FFu);
    bus.setKeyState(0u, true);  // A
    assert(bus.read16(cpu, 0x04000130u) == 0x03FEu);
    bus.setKeyState(9u, true);  // L
    assert(bus.read16(cpu, 0x04000130u) == 0x01FEu);
    bus.write16(cpu, 0x04000130u, 0u);
    assert(bus.read16(cpu, 0x04000130u) == 0x01FEu);
    bus.setKeyState(0u, false);
    bus.setKeyState(9u, false);
    assert(bus.read16(cpu, 0x04000130u) == 0x03FFu);
  }

  bus.setKeyState(10u, true);  // invalid indices are ignored
  assert(bus.read16(NDSBus::Cpu::Arm9, 0x04000130u) == 0x03FFu);
  bus.setKeyState(4u, true);
  bus.reset();
  assert(bus.read16(NDSBus::Cpu::Arm9, 0x04000130u) == 0x03FFu);
}

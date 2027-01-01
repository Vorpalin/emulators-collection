#include "emulators/bus/nds_bus/NDSBus.hh"

#include <cassert>
#include <cstdint>

int main() {
  NDSBus bus;
  using Cpu = NDSBus::Cpu;

  // Main RAM is visible to both processors and supports little-endian access.
  bus.write32(Cpu::Arm9, NDSBus::kMainRamBase + 0x10u, 0x12345678u);
  assert(bus.read32(Cpu::Arm7, NDSBus::kMainRamBase + 0x10u) == 0x12345678u);
  assert(bus.read8(Cpu::Arm7, NDSBus::kMainRamBase + 0x10u) == 0x78u);

  // The initial shared-WRAM window is visible to both processors.
  bus.write16(Cpu::Arm7, NDSBus::kSharedWramBase + 0x20u, 0xABCDu);
  assert(bus.read16(Cpu::Arm9, NDSBus::kSharedWramBase + 0x20u) == 0xABCDu);

  // ARM7 private WRAM is not visible through the ARM9 bus.
  bus.write8(Cpu::Arm7, NDSBus::kArm7WramBase, 0x5Au);
  assert(bus.read8(Cpu::Arm7, NDSBus::kArm7WramBase) == 0x5Au);
  assert(bus.read8(Cpu::Arm9, NDSBus::kArm7WramBase) == 0xFFu);

  // Unmapped regions return the current open-bus placeholder.
  assert(bus.read8(Cpu::Arm9, 0x01000000u) == 0xFFu);

  bus.reset();
  assert(bus.read32(Cpu::Arm9, NDSBus::kMainRamBase + 0x10u) == 0u);
  assert(bus.read16(Cpu::Arm7, NDSBus::kSharedWramBase + 0x20u) == 0u);
  return 0;
}

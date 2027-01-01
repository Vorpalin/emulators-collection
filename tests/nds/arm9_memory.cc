#include "emulators/bus/nds_arm9_memory/NDSARM9Memory.hh"

#include <cassert>
#include <cstdint>

int main() {
  NDSBus bus;
  NDSCP15 cp15;
  NDSARM9Memory memory(bus, cp15);

  constexpr uint32_t ram = NDSBus::kMainRamBase;
  memory.write32(ram, 0x12345678u);
  assert(memory.read32(ram) == 0x12345678u);
  assert(memory.fetch32(ram) == 0x12345678u);

  // Ordinary memory accesses retain the bus's native access widths.
  memory.write16(ram + 4u, 0xABCDu);
  assert(memory.read16(ram + 4u) == 0xABCDu);
  memory.write32(ram + 8u, 0x89ABCDEFu);
  assert(memory.read32(ram + 8u) == 0x89ABCDEFu);

  // Enable the fixed 32 KiB ITCM at address zero.
  cp15.writeRegister(0, 1, 0, 0,
                     NDSCP15::kControlITCMEnable);
  memory.write32(0, 0xE3A0002Au);
  assert(memory.read32(0) == 0xE3A0002Au);
  assert(memory.fetch32(0) == 0xE3A0002Au);
  assert(bus.read32(NDSBus::Cpu::Arm9, 0) == 0xFFFFFFFFu);

  // Configure a 16 KiB DTCM window at 0x027C0000.
  cp15.writeRegister(0, 9, 1, 0, 0x027C0000u | (5u << 1u));
  cp15.writeRegister(0, 1, 0, 0,
                     NDSCP15::kControlITCMEnable |
                         NDSCP15::kControlDTCMEnable);
  memory.write16(0x027C0002u, 0xBEEFu);
  assert(memory.read16(0x027C0002u) == 0xBEEFu);
  assert(bus.read16(NDSBus::Cpu::Arm9, 0x027C0002u) == 0u);

  // Data TCM does not replace the ordinary instruction-fetch bus.
  assert(memory.fetch32(0x027C0000u) ==
         bus.read32(NDSBus::Cpu::Arm9, 0x027C0000u));
}

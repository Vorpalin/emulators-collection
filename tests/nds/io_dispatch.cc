#include <cassert>
#include <cstdint>

#include "emulators/bus/nds_bus/NDSBus.hh"

int main() {
  NDSBus bus;
  bool readCalled = false;
  bool writeCalled = false;
  bus.setIoCallbacks(
      [&readCalled](NDSBus::Cpu cpu, uint32_t address, unsigned width,
                    uint32_t& value) {
        if (cpu != NDSBus::Cpu::Arm7 || address != 0x04000100u ||
            width != 2u)
          return false;
        readCalled = true;
        value = 0xBEEFu;
        return true;
      },
      [&writeCalled](NDSBus::Cpu cpu, uint32_t address, unsigned width,
                     uint32_t value) {
        if (cpu != NDSBus::Cpu::Arm9 || address != 0x04000104u ||
            width != 4u || value != 0x12345678u)
          return false;
        writeCalled = true;
        return true;
      });

  assert(bus.read16(NDSBus::Cpu::Arm7, 0x04000100u) == 0xBEEFu);
  assert(readCalled);
  bus.write32(NDSBus::Cpu::Arm9, 0x04000104u, 0x12345678u);
  assert(writeCalled);

  // Unhandled accesses continue through the ordinary memory-map decoder.
  bus.write32(NDSBus::Cpu::Arm9, NDSBus::kMainRamBase, 0xA1B2C3D4u);
  assert(bus.read32(NDSBus::Cpu::Arm9, NDSBus::kMainRamBase) == 0xA1B2C3D4u);
  return 0;
}

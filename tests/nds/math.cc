#include <cassert>
#include <cstdint>

#include "emulators/console/nds/NDSConsole.hh"

namespace {

constexpr auto kArm9 = NDSBus::Cpu::Arm9;

void write64(NDSBus& bus, uint32_t address, uint64_t value) {
  bus.write32(kArm9, address, static_cast<uint32_t>(value));
  bus.write32(kArm9, address + 4u, static_cast<uint32_t>(value >> 32u));
}

uint64_t read64(NDSBus& bus, uint32_t address) {
  return bus.read32(kArm9, address) |
         (uint64_t{bus.read32(kArm9, address + 4u)} << 32u);
}

}  // namespace

int main() {
  NDSConsole console;
  NDSBus& bus = console.bus();

  // 32/32 signed division.
  write64(bus, 0x04000290u, static_cast<uint32_t>(-7));
  write64(bus, 0x04000298u, 2u);
  assert(read64(bus, 0x040002A0u) == static_cast<uint64_t>(-3));
  assert(read64(bus, 0x040002A8u) == static_cast<uint64_t>(-1));

  // Divide by zero in 32-bit mode.
  write64(bus, 0x04000290u, 5u);
  write64(bus, 0x04000298u, 0u);
  assert(read64(bus, 0x040002A0u) == 0x00000000FFFFFFFFu);
  assert(read64(bus, 0x040002A8u) == 5u);
  assert((bus.read16(kArm9, 0x04000280u) & 0x4000u) != 0u);

  // 64/64 division, including the overflow case.
  bus.write16(kArm9, 0x04000280u, 2u);
  write64(bus, 0x04000290u, 0x8000000000000000u);
  write64(bus, 0x04000298u, ~uint64_t{0});
  assert(read64(bus, 0x040002A0u) == 0x8000000000000000u);
  assert(read64(bus, 0x040002A8u) == 0u);

  // 32-bit and 64-bit square roots.
  write64(bus, 0x040002B8u, 0x0000000100000090u);
  assert(bus.read32(kArm9, 0x040002B4u) == 12u);
  bus.write16(kArm9, 0x040002B0u, 1u);
  assert(bus.read32(kArm9, 0x040002B4u) == 65536u);

  console.reset();
  assert(bus.read32(kArm9, 0x040002B4u) == 0u);
  return 0;
}

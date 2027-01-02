#include "emulators/console/nds/NDSConsole.hh"

#include <cassert>
#include <cstdint>

namespace {

constexpr auto kArm9 = NDSBus::Cpu::Arm9;
constexpr uint32_t kOne = 4096u;

void port(NDSBus& bus, uint32_t command, uint32_t value) {
  bus.write32(kArm9, 0x04000400u + command * 4u, value);
}

// Element (0,0) of the clip matrix.
uint32_t clip(NDSBus& bus) { return bus.read32(kArm9, 0x04000640u); }

void scale(NDSBus& bus, uint32_t factor) {
  for (int axis = 0; axis < 3; ++axis) port(bus, 0x1Bu, factor);
}

}  // namespace

int main() {
  NDSConsole console;
  NDSBus& bus = console.bus();

  // The FIFO reads as empty, less than half full and idle.
  assert(bus.read32(kArm9, 0x04000600u) == (3u << 25u));

  // Mode 2 drives the position and vector matrices; SCALE skips the vector one.
  port(bus, 0x10u, 2u);
  port(bus, 0x15u, 0u);
  port(bus, 0x11u, 0u);  // push
  assert(((bus.read32(kArm9, 0x04000600u) >> 8u) & 31u) == 1u);
  scale(bus, 2u * kOne);
  assert(clip(bus) == 2u * kOne);
  assert(bus.read32(kArm9, 0x04000680u) == kOne);
  port(bus, 0x13u, 5u);  // store
  port(bus, 0x12u, 1u);  // pop one level
  assert(clip(bus) == kOne);
  port(bus, 0x14u, 5u);  // restore
  assert(clip(bus) == 2u * kOne);

  // Underflow sets the error flag until bit 15 is written.
  port(bus, 0x12u, 1u);
  assert((bus.read16(kArm9, 0x04000600u) & 0x8000u) != 0u);
  bus.write16(kArm9, 0x04000600u, 0x8000u);
  assert((bus.read16(kArm9, 0x04000600u) & 0x8000u) == 0u);

  // The FIFO interrupt stays asserted while its condition holds.
  assert((bus.read32(kArm9, 0x04000214u) & (1u << 21u)) == 0u);
  bus.write32(kArm9, 0x04000600u, 2u << 30u);
  bus.write32(kArm9, 0x04000214u, 1u << 21u);
  assert((bus.read32(kArm9, 0x04000214u) & (1u << 21u)) != 0u);
  bus.write32(kArm9, 0x04000600u, 0u);
  bus.write32(kArm9, 0x04000214u, 1u << 21u);
  assert((bus.read32(kArm9, 0x04000214u) & (1u << 21u)) == 0u);

  // DMA start mode 7 feeds the geometry FIFO.
  bus.write32(kArm9, 0x02000000u, 0x00000015u);  // packed MTX_IDENTITY
  bus.write32(kArm9, 0x040000B0u, 0x02000000u);
  bus.write32(kArm9, 0x040000B4u, 0x04000400u);
  bus.write32(kArm9, 0x040000B8u,
              (1u << 31u) | (7u << 27u) | (1u << 26u) | (2u << 21u) | 1u);
  // DMA requests are queued and serviced by the machine scheduler.
  console.stepFrame();
  assert(clip(bus) == kOne);
  return 0;
}

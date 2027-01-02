#include "emulators/console/nds/NDSConsole.hh"

#include <cassert>
#include <cstdint>
#include <vector>

namespace {

constexpr auto kArm9 = NDSBus::Cpu::Arm9;
constexpr uint32_t kOne = 4096u;

void putWord(std::vector<uint8_t>& rom, std::size_t offset, uint32_t value) {
  for (unsigned i = 0; i < 4u; ++i)
    rom[offset + i] = static_cast<uint8_t>(value >> (i * 8u));
}

std::vector<uint8_t> makeRom() {
  std::vector<uint8_t> rom(0x400u, 0u);
  putWord(rom, 0x20u, 0x200u);
  putWord(rom, 0x24u, 0x02000000u);
  putWord(rom, 0x28u, 0x02000000u);
  putWord(rom, 0x2Cu, 4u);
  putWord(rom, 0x30u, 0x300u);
  putWord(rom, 0x34u, 0x03800000u);
  putWord(rom, 0x38u, 0x03800000u);
  putWord(rom, 0x3Cu, 4u);
  putWord(rom, 0x200u, 0xEAFFFFFEu);
  putWord(rom, 0x300u, 0xEAFFFFFEu);
  return rom;
}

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
  const auto rom = makeRom();
  assert(console.loadProgram(rom.data(), rom.size()));
  NDSBus& bus = console.bus();

  // The FIFO reads as empty, less than half full and idle.
  assert(bus.read32(kArm9, 0x04000600u) == (3u << 25u));

  // Mode 2 drives the position and vector matrices; SCALE skips the vector one.
  port(bus, 0x10u, 2u);
  port(bus, 0x15u, 0u);
  port(bus, 0x11u, 0u);  // push
  console.threeD().advanceCycles(100u);
  assert(((bus.read32(kArm9, 0x04000600u) >> 8u) & 31u) == 1u);
  scale(bus, 2u * kOne);
  console.threeD().advanceCycles(100000u);
  assert(clip(bus) == 2u * kOne);
  assert(bus.read32(kArm9, 0x04000680u) == kOne);
  port(bus, 0x13u, 5u);  // store
  port(bus, 0x12u, 1u);  // pop one level
  console.threeD().advanceCycles(100u);
  assert(clip(bus) == kOne);
  port(bus, 0x14u, 5u);  // restore
  console.threeD().advanceCycles(100000u);
  assert(clip(bus) == 2u * kOne);

  // Underflow sets the error flag until bit 15 is written.
  port(bus, 0x12u, 1u);
  console.threeD().advanceCycles(100u);
  assert((bus.read16(kArm9, 0x04000600u) & 0x8000u) != 0u);
  bus.write16(kArm9, 0x04000600u, 0x8000u);
  assert((bus.read16(kArm9, 0x04000600u) & 0x8000u) == 0u);

  // FIFO IRQ mode 1 is less-than-half-full; mode 2 is empty.
  assert((bus.read32(kArm9, 0x04000214u) & (1u << 21u)) == 0u);
  bus.write32(kArm9, 0x04000600u, 1u << 30u);
  assert(console.threeD().fifoIrqPending());
  bus.write32(kArm9, 0x04000600u, 2u << 30u);
  bus.write32(kArm9, 0x04000214u, 1u << 21u);
  assert((bus.read32(kArm9, 0x04000214u) & (1u << 21u)) != 0u);
  bus.write32(kArm9, 0x04000600u, 0u);
  bus.write32(kArm9, 0x04000214u, 1u << 21u);
  assert((bus.read32(kArm9, 0x04000214u) & (1u << 21u)) == 0u);

  // POS_TEST transforms a complete 12.4 coordinate through the clip matrix.
  port(bus, 0x10u, 0u);
  port(bus, 0x15u, 0u);
  port(bus, 0x10u, 1u);
  port(bus, 0x15u, 0u);
  port(bus, 0x71u, kOne | (2u * kOne << 16u));
  port(bus, 0x71u, 3u * kOne);
  console.threeD().advanceCycles(100u);
  assert(bus.read32(kArm9, 0x04000620u) == kOne);
  assert(bus.read32(kArm9, 0x04000624u) == 2u * kOne);
  assert(bus.read32(kArm9, 0x04000628u) == 3u * kOne);
  assert(bus.read32(kArm9, 0x0400062Cu) == kOne);

  // VEC_TEST uses the directional matrix and returns signed 4.12 values.
  port(bus, 0x10u, 2u);
  port(bus, 0x15u, 0u);
  port(bus, 0x72u, 128u | (256u << 10u) | (64u << 20u));
  console.threeD().advanceCycles(100u);
  assert(bus.read32(kArm9, 0x04000630u) == (1024u | (2048u << 16u)));
  assert(bus.read16(kArm9, 0x04000634u) == 512u);

  // A non-uniform scale transforms directions with the inverse-transpose
  // matrix, preserving perpendicularity and normal magnitude semantics.
  port(bus, 0x10u, 2u);
  port(bus, 0x15u, 0u);
  port(bus, 0x1Bu, 2u * kOne);
  port(bus, 0x1Bu, 4u * kOne);
  port(bus, 0x1Bu, kOne);
  port(bus, 0x72u, 512u | (512u << 10u) | (512u << 20u));
  console.threeD().advanceCycles(100u);
  assert(bus.read16(kArm9, 0x04000630u) == 2048u);
  assert(bus.read16(kArm9, 0x04000632u) == 1024u);
  assert(bus.read16(kArm9, 0x04000634u) == 4096u);

  // BOX_TEST checks all eight transformed corners against the six clip planes.
  port(bus, 0x29u, (31u << 16u) | (1u << 12u) | (1u << 13u));
  port(bus, 0x40u, 0u);
  port(bus, 0x41u, 0u);
  port(bus, 0x70u, static_cast<uint16_t>(-1024) |
                       (uint32_t{static_cast<uint16_t>(-1024)} << 16u));
  port(bus, 0x70u, static_cast<uint16_t>(-1024) |
                       (uint32_t{static_cast<uint16_t>(2048)} << 16u));
  port(bus, 0x70u, static_cast<uint16_t>(2048) |
                       (uint32_t{static_cast<uint16_t>(2048)} << 16u));
  console.threeD().advanceCycles(200u);
  assert((bus.read32(kArm9, 0x04000600u) & 2u) != 0u);
  port(bus, 0x70u, 2u * kOne);
  port(bus, 0x70u, 0u | (uint32_t{static_cast<uint16_t>(2048)} << 16u));
  port(bus, 0x70u, 2048u | (uint32_t{static_cast<uint16_t>(2048)} << 16u));
  console.threeD().advanceCycles(200u);
  assert((bus.read32(kArm9, 0x04000600u) & 2u) == 0u);

  // FIFO command latency is visible in GXSTAT: MTX_IDENTITY takes 19 cycles.
  port(bus, 0x10u, 0u);
  console.threeD().advanceCycles(1u);
  port(bus, 0x15u, 0u);
  assert((bus.read32(kArm9, 0x04000600u) & (1u << 27u)) != 0u);
  console.threeD().advanceCycles(18u);
  assert((bus.read32(kArm9, 0x04000600u) & (1u << 27u)) != 0u);
  console.threeD().advanceCycles(1u);
  assert((bus.read32(kArm9, 0x04000600u) & (1u << 27u)) == 0u);

  // Immediate DMA feeds the geometry FIFO through the normal bus path.
  // A valid looping ROM keeps the machine scheduler active for DMA service.
  bus.write32(kArm9, 0x02000000u, 0x00000015u);  // packed MTX_IDENTITY
  bus.write32(kArm9, 0x040000B0u, 0x02000000u);
  bus.write32(kArm9, 0x040000B4u, 0x04000400u);
  bus.write32(kArm9, 0x040000B8u,
              (1u << 31u) | (1u << 26u) | 1u);
  // DMA requests are queued and serviced by the machine scheduler.
  console.stepFrame();
  assert(clip(bus) == kOne);
  return 0;
}

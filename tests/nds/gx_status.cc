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

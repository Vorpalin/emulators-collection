#include "emulators/console/nds/NDSConsole.hh"

#include <cassert>
#include <cstdint>

namespace {

constexpr auto kArm9 = NDSBus::Cpu::Arm9;
constexpr std::size_t kCentre = 96u * 256u + 128u;

void port(NDSBus& bus, uint32_t command, uint32_t value) {
  bus.write32(kArm9, 0x04000400u + command * 4u, value);
}

void vertex(NDSBus& bus, int x, int y, int z) {
  port(bus, 0x23u, static_cast<uint16_t>(x) |
                       (uint32_t{static_cast<uint16_t>(y)} << 16u));
  port(bus, 0x23u, static_cast<uint16_t>(z));
}

void triangle(NDSBus& bus, int z) {
  port(bus, 0x40u, 0u);
  vertex(bus, -3072, -3072, z);
  vertex(bus, 3072, -3072, z);
  vertex(bus, 0, 3072, z);
}

// Normal facing +Z with the given 10-bit component.
constexpr uint32_t kNormal = 511u << 20u;
// Light shining towards -Z (-512 in 10 bits).
constexpr uint32_t kLight = 512u << 20u;

}  // namespace

int main() {
  NDSConsole console;
  NDSBus& bus = console.bus();
  const auto& frame = console.threeD().framebuffer();

  port(bus, 0x10u, 2u);
  port(bus, 0x15u, 0u);
  port(bus, 0x32u, kLight);
  port(bus, 0x33u, 0x7FFFu);          // white light 0
  port(bus, 0x30u, 0x001Fu);          // red diffuse
  port(bus, 0x31u, 0x03E0u << 16u);   // green emission

  // With light 0 enabled the color is diffuse plus emission.
  port(bus, 0x29u, (31u << 16u) | 1u);
  port(bus, 0x40u, 0u);
  port(bus, 0x21u, kNormal);
  vertex(bus, -3072, -3072, 0);
  vertex(bus, 3072, -3072, 0);
  vertex(bus, 0, 3072, 0);
  port(bus, 0x50u, 0u);
  console.threeD().onVBlank();
  assert(((frame[kCentre] >> 16u) & 0xFFu) >= 254u);
  assert((frame[kCentre] & 0xFFFFu) == 0xFF00u);

  // A translucent blue polygon in front blends with an opaque red one, even
  // when it is submitted first.
  bus.write16(kArm9, 0x04000060u, 8u);
  port(bus, 0x29u, 15u << 16u);
  port(bus, 0x20u, 0x7C00u);
  triangle(bus, -1024);
  port(bus, 0x29u, 31u << 16u);
  port(bus, 0x20u, 0x001Fu);
  triangle(bus, 1024);
  port(bus, 0x50u, 0u);
  console.threeD().onVBlank();
  const uint32_t mixed = frame[kCentre];
  assert((mixed >> 24u) == 255u);
  assert(((mixed >> 16u) & 0xFFu) > 100u && ((mixed >> 16u) & 0xFFu) < 150u);
  assert((mixed & 0xFFu) > 100u && (mixed & 0xFFu) < 150u);
  return 0;
}

#include "emulators/console/nds/NDSConsole.hh"

#include <cassert>
#include <cstdint>

namespace {

constexpr auto kArm9 = NDSBus::Cpu::Arm9;

void port(NDSBus& bus, uint32_t command, uint32_t value) {
  bus.write32(kArm9, 0x04000400u + command * 4u, value);
}

uint32_t pair(int low, int high) {
  return static_cast<uint16_t>(low) |
         (uint32_t{static_cast<uint16_t>(high)} << 16u);
}

// A triangle covering the screen centre, every vertex at texel (1, 0).
void drawTriangle(NDSBus& bus) {
  port(bus, 0x40u, 0u);
  port(bus, 0x22u, pair(16, 0));
  for (const auto& [x, y] : {std::pair{-3072, -3072}, std::pair{3072, -3072},
                             std::pair{0, 3072}}) {
    port(bus, 0x23u, pair(x, y));
    port(bus, 0x23u, 0u);
  }
  port(bus, 0x50u, 0u);
}

}  // namespace

int main() {
  NDSConsole console;
  NDSBus& bus = console.bus();
  const auto& frame = console.threeD().framebuffer();
  constexpr std::size_t kCentre = 96u * 256u + 128u;

  // 16-color texture in bank A, palette in bank E.
  bus.write8(kArm9, 0x04000240u, 0x80u);
  bus.write16(kArm9, 0x06800000u, 0x0010u);  // texel 1 = index 1
  bus.write8(kArm9, 0x04000244u, 0x80u);
  bus.write16(kArm9, 0x06880002u, 0x03E0u);  // index 1: green
  bus.write8(kArm9, 0x04000240u, 0x83u);     // A -> texture slot 0
  bus.write8(kArm9, 0x04000244u, 0x83u);     // E -> texture palette
  bus.write16(kArm9, 0x04000060u, 1u);       // DISP3DCNT: textures on

  port(bus, 0x10u, 0u);
  port(bus, 0x15u, 0u);
  port(bus, 0x10u, 1u);
  port(bus, 0x15u, 0u);
  port(bus, 0x20u, 0x7FFFu);
  port(bus, 0x29u, 31u << 16u);
  port(bus, 0x2Au, 3u << 26u);  // 8x8, 16 colors
  port(bus, 0x2Bu, 0u);
  drawTriangle(bus);
  assert(frame[kCentre] == 0xFF00FF00u);

  // Nothing is redrawn without SWAP_BUFFERS.
  port(bus, 0x20u, 0x001Fu);
  console.threeD().render();
  assert(frame[kCentre] == 0xFF00FF00u);

  // With texturing disabled the vertex color is used.
  bus.write16(kArm9, 0x04000060u, 0u);
  drawTriangle(bus);
  assert(frame[kCentre] == 0xFFFF0000u);

  // Packed commands through GXFIFO: COLOR then BEGIN_VTXS in one word.
  bus.write32(kArm9, 0x04000400u, 0x00004020u);
  bus.write32(kArm9, 0x04000400u, 0x7C00u);
  bus.write32(kArm9, 0x04000400u, 0u);
  for (const auto& [x, y] : {std::pair{-3072, -3072}, std::pair{3072, -3072},
                             std::pair{0, 3072}}) {
    bus.write32(kArm9, 0x04000400u, 0x23u);
    bus.write32(kArm9, 0x04000400u, pair(x, y));
    bus.write32(kArm9, 0x04000400u, 0u);
  }
  port(bus, 0x50u, 0u);
  assert(frame[kCentre] == 0xFF0000FFu);
  return 0;
}

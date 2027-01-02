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
void drawTriangle(NDSConsole& console, NDSBus& bus, int s = 16, int t = 0) {
  port(bus, 0x40u, 0u);
  port(bus, 0x22u, pair(s, t));
  for (const auto& [x, y] : {std::pair{-3072, -3072}, std::pair{3072, -3072},
                             std::pair{0, 3072}}) {
    port(bus, 0x23u, pair(x, y));
    port(bus, 0x23u, 0u);
  }
  port(bus, 0x50u, 0u);
  console.threeD().advanceCycles(100000u);
  console.threeD().onVBlank();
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
  drawTriangle(console, bus);
  assert(frame[kCentre] == 0xFF00FF00u);

  // Nothing is redrawn without SWAP_BUFFERS.
  port(bus, 0x20u, 0x001Fu);
  console.threeD().render();
  assert(frame[kCentre] == 0xFF00FF00u);

  // With texturing disabled the vertex color is used.
  bus.write16(kArm9, 0x04000060u, 0u);
  drawTriangle(console, bus);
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

  // Build four compressed 4x4 blocks while the banks are CPU-visible in
  // LCDC mode, then route A to texture slot 0, B to slot 1 and E to palettes.
  bus.write8(kArm9, 0x04000240u, 0x80u);
  bus.write8(kArm9, 0x04000241u, 0x80u);
  bus.write8(kArm9, 0x04000244u, 0x80u);
  bus.write32(kArm9, 0x06800000u, 0xE4E4E4E4u);
  bus.write32(kArm9, 0x06800004u, 0xE4E4E4E4u);
  bus.write32(kArm9, 0x06800008u, 0xE4E4E4E4u);
  bus.write32(kArm9, 0x0680000Cu, 0xE4E4E4E4u);
  bus.write16(kArm9, 0x06820000u, 0x0000u);  // block 0: palette, transparent
  bus.write16(kArm9, 0x06820002u, 0x4000u);  // block 1: average, transparent
  bus.write16(kArm9, 0x06820004u, 0x8000u);  // block 2: four palette colors
  bus.write16(kArm9, 0x06820006u, 0xC000u);  // block 3: interpolated colors
  bus.write16(kArm9, 0x06880000u, 0x001Fu);  // color 0: red
  bus.write16(kArm9, 0x06880002u, 0x03E0u);  // color 1: green
  bus.write16(kArm9, 0x06880004u, 0x7C00u);  // color 2: blue
  bus.write16(kArm9, 0x06880006u, 0x7FFFu);  // color 3: white
  bus.write8(kArm9, 0x04000240u, 0x83u);     // A -> texture slot 0
  bus.write8(kArm9, 0x04000241u, 0x8Bu);     // B -> texture slot 1
  bus.write8(kArm9, 0x04000244u, 0x83u);     // E -> texture palette slot 0
  bus.write16(kArm9, 0x04000060u, 1u);
  port(bus, 0x10u, 0u);
  port(bus, 0x15u, 0u);
  port(bus, 0x10u, 1u);
  port(bus, 0x15u, 0u);
  port(bus, 0x20u, 0x7FFFu);
  port(bus, 0x29u, 31u << 16u);
  port(bus, 0x2Au, 5u << 26u);  // compressed 4x4, 8x8 texture
  port(bus, 0x2Bu, 0u);

  // Mode 0 selects palette color 2 for texel 2; texel 3 is transparent.
  drawTriangle(console, bus, 32, 0);
  console.threeD().onVBlank();
  assert(frame[kCentre] == 0xFF0000FFu);
  drawTriangle(console, bus, 48, 0);
  console.threeD().onVBlank();
  assert(frame[kCentre] == 0u);

  // Mode 1 interpolates colors 0 and 1; mode 2 reads all four palette colors.
  drawTriangle(console, bus, 96, 0);
  console.threeD().onVBlank();
  assert(frame[kCentre] == 0xFF7B7B00u);
  drawTriangle(console, bus, 32, 96);
  console.threeD().onVBlank();
  assert(frame[kCentre] == 0xFF0000FFu);

  // Mode 3 interpolates both remaining colors from its two palette entries.
  drawTriangle(console, bus, 96, 96);
  console.threeD().onVBlank();
  assert(frame[kCentre] == 0xFF9C5A00u);
  drawTriangle(console, bus, 112, 96);
  console.threeD().onVBlank();
  assert(frame[kCentre] == 0xFF5A9C00u);
  return 0;
}

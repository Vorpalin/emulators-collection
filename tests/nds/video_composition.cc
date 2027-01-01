#include "emulators/bus/nds_bus/NDSBus.hh"
#include "emulators/ppu/nds_video/NDSVideo.hh"

#include <cassert>
#include <cstdint>

int main() {
  NDSBus bus;
  NDSVideo video;
  NDSVideo::Frame frame{};

  // Engine A: BG0 text map at 06000800, tile 1 at character base 0.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000240u, 0x81u); // VRAM A -> A BG
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u, 1u << 8u); // enable BG0
  bus.write16(NDSBus::Cpu::Arm9, 0x04000008u, 1u << 8u); // screen base 1
  bus.write16(NDSBus::Cpu::Arm9, 0x06000800u, 1u); // tile 1
  bus.write8(NDSBus::Cpu::Arm9, 0x06000020u, 0x01u); // pixel 0 = palette 1
  bus.write16(NDSBus::Cpu::Arm9, 0x05000002u, 0x001Fu); // red
  bus.write16(NDSBus::Cpu::Arm9, 0x05000202u, 0x7C00u); // OBJ blue
  bus.write8(NDSBus::Cpu::Arm9, 0x04000241u, 0x82u); // VRAM B -> A OBJ
  bus.write8(NDSBus::Cpu::Arm9, 0x06400000u, 0x01u); // OBJ tile 0 pixel 0
  bus.write16(NDSBus::Cpu::Arm9, 0x07000000u, 0u); // OBJ 0: y=0, square
  bus.write16(NDSBus::Cpu::Arm9, 0x07000002u, 1u); // x=1, 8x8
  bus.write16(NDSBus::Cpu::Arm9, 0x07000004u, 0u); // tile 0, priority 0
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              (1u << 12u) | (1u << 8u) | (1u << 4u)); // BG0 + OBJ, 1D

  // Engine B: its own BG0 map, VRAM and palette.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000248u, 0x81u); // VRAM H -> B BG
  bus.write16(NDSBus::Cpu::Arm9, 0x04001000u, 1u << 8u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04001008u, 1u << 8u);
  bus.write16(NDSBus::Cpu::Arm9, 0x06200800u, 1u);
  bus.write8(NDSBus::Cpu::Arm9, 0x06200020u, 0x01u);
  bus.write16(NDSBus::Cpu::Arm9, 0x05000402u, 0x03E0u); // green

  assert(bus.read16(NDSBus::Cpu::Arm9, 0x04001000u) == 0x0100u);
  assert(bus.read16(NDSBus::Cpu::Arm9, 0x04001008u) == 0x0100u);
  assert(bus.read16(NDSBus::Cpu::Arm9, 0x06200800u) == 1u);
  assert(bus.readPaletteByte(0x402u) == 0xE0u);
  // Engine B has an independent 4 KiB register window; writes must stick.
  bus.write16(NDSBus::Cpu::Arm9, 0x0400100Cu, 0x0123u);
  assert(bus.read16(NDSBus::Cpu::Arm9, 0x0400100Cu) == 0x0123u);
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);
  assert(frame[1] == 0xFF0000FFu);
  assert(frame[NDSVideo::kScreenHeight * NDSVideo::kWidth] ==
         0xFF00FF00u);

  // Affine BG2 on engine A: identity matrix, 8bpp tile map and palette.
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              (1u << 16u) | (1u << 10u)); // mode 1, BG2 enabled
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Cu, 2u << 8u); // map at +0x1000
  bus.write8(NDSBus::Cpu::Arm9, 0x06001000u, 1u); // tile index 1
  bus.write8(NDSBus::Cpu::Arm9, 0x06000040u, 2u); // first 8bpp pixel
  bus.write16(NDSBus::Cpu::Arm9, 0x05000004u, 0x001Fu); // red palette entry 2
  bus.write16(NDSBus::Cpu::Arm9, 0x04000020u, 0x0100u); // PA = 1.0
  bus.write16(NDSBus::Cpu::Arm9, 0x04000026u, 0x0100u); // PD = 1.0
  bus.write32(NDSBus::Cpu::Arm9, 0x04000028u, 0u); // reference X
  bus.write32(NDSBus::Cpu::Arm9, 0x0400002Cu, 0u); // reference Y
  bus.write16(NDSBus::Cpu::Arm9, 0x04000304u, 0u);
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);

  // POWCNT1 bit 15 swaps the two physical screens.
  bus.write16(NDSBus::Cpu::Arm9, 0x04000304u, 0x8000u);
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF00FF00u);
  assert(frame[NDSVideo::kScreenHeight * NDSVideo::kWidth] ==
         0xFFFF0000u);

  bus.write16(NDSBus::Cpu::Arm9, 0x04000304u, 0u);
  // The initial 3D rasterizer feeds engine A's BG0 when DISPCNT bit 3 is set.
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              (1u << 3u) | (1u << 8u)); // BG0 3D + BG0 enabled
  video.threeD().beginFrame();
  const NDS3DEngine::Vertex left{-0.8F, -0.8F, 0.8F, 1.0F};
  const NDS3DEngine::Vertex right{0.8F, -0.8F, 0.8F, 1.0F};
  const NDS3DEngine::Vertex top{0.0F, 0.8F, 0.8F, 1.0F};
  video.threeD().submitTriangle(left, right, top, 0xFFFF0000u);
  video.threeD().submitTriangle(
      {-0.8F, -0.8F, 0.2F, 1.0F}, {0.8F, -0.8F, 0.2F, 1.0F},
      {0.0F, 0.8F, 0.2F, 1.0F}, 0xFF0000FFu);
  video.renderFrame(bus, frame);
  assert(frame[96u * NDSVideo::kWidth + 128u] == 0xFF0000FFu);

  return 0;
}

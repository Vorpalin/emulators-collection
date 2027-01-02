#include "emulators/bus/nds_bus/NDSBus.hh"
#include "emulators/ppu/nds_video/NDSVideo.hh"

#include <cassert>
#include <cstdint>

int main() {
  NDSBus bus;
  NDSVideo video;
  NDSVideo::Frame frame{};

  bus.write16(NDSBus::Cpu::Arm9, 0x04000304u, 0x8000u); // engine A on top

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
  // OAM powers up as visible zeroed 8x8 sprites; keep only OBJ 0 active.
  for (uint32_t i = 1u; i < 128u; ++i)
    bus.write16(NDSBus::Cpu::Arm9, 0x07000000u + i * 8u, 0x0200u);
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
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);
  assert(frame[1] == 0xFF0000FFu);
  // When OBJ and BG0 have equal priority, OBJ is drawn in front.
  bus.write8(NDSBus::Cpu::Arm9, 0x06000020u, 0x11u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[1] == 0xFF0000FFu);
  bus.write8(NDSBus::Cpu::Arm9, 0x06000020u, 0x01u);
  assert(frame[NDSVideo::kScreenHeight * NDSVideo::kWidth] ==
         0xFF00FF00u);

  // Capture the composed main-engine output into LCDC-mapped VRAM C.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000242u, 0x80u); // bank C -> LCDC
  bus.write32(NDSBus::Cpu::Arm9, 0x04000064u,
              (1u << 31u) | (3u << 20u) | (2u << 16u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  const uint16_t captured =
      static_cast<uint16_t>(bus.readVramBankByte(2u, 0u) |
                            (uint16_t{bus.readVramBankByte(2u, 1u)} << 8u));
  assert(captured == 0xFC00u); // opaque RGB555 red
  assert((bus.read32(NDSBus::Cpu::Arm9, 0x04000064u) &
          (1u << 31u)) == 0u); // one-shot capture clears its busy flag

  // Source B can consume 15-bit pixels from the main-memory display FIFO.
  bus.write32(NDSBus::Cpu::Arm9, 0x04000068u, 0x7C00001Fu);
  bus.write32(NDSBus::Cpu::Arm9, 0x04000064u,
              (1u << 31u) | (1u << 29u) | (1u << 25u) |
                  (2u << 16u) | (1u << 18u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  const uint16_t fifoRed =
      static_cast<uint16_t>(bus.readVramBankByte(2u, 0x8000u) |
                            (uint16_t{bus.readVramBankByte(2u, 0x8001u)}
                             << 8u));
  const uint16_t fifoBlue =
      static_cast<uint16_t>(bus.readVramBankByte(2u, 0x8002u) |
                            (uint16_t{bus.readVramBankByte(2u, 0x8003u)}
                             << 8u));
  assert(fifoRed == 0x801Fu);
  assert(fifoBlue == 0xFC00u);

  // A+B capture blends opaque red from engine A with opaque blue from FIFO.
  // DS RGB555 stores red in bits 0-4 and blue in bits 10-14.
  bus.write32(NDSBus::Cpu::Arm9, 0x04000068u, 0x001F001Fu);
  bus.write32(NDSBus::Cpu::Arm9, 0x04000064u,
              (1u << 31u) | (2u << 29u) | (1u << 25u) |
                  (2u << 16u) | (2u << 18u) | (8u << 8u) | 8u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  const uint16_t blended =
      static_cast<uint16_t>(bus.readVramBankByte(2u, 0x10000u) |
                            (uint16_t{bus.readVramBankByte(2u, 0x10001u)}
                             << 8u));
  assert(blended == 0xBC0Fu);

  // Capture size 0 is 128x128; with destination offset 3 the final
  // pixel lands at the last halfword of a 128 KiB LCDC bank without wrapping.
  bus.write32(NDSBus::Cpu::Arm9, 0x04000064u,
              (1u << 31u) | (2u << 16u) | (3u << 18u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  const uint16_t capture128First =
      static_cast<uint16_t>(bus.readVramBankByte(2u, 0x18000u) |
          (uint16_t{bus.readVramBankByte(2u, 0x18001u)} << 8u));
  const uint16_t capture128Last =
      static_cast<uint16_t>(bus.readVramBankByte(2u, 0x1FFFEu) |
          (uint16_t{bus.readVramBankByte(2u, 0x1FFFFu)} << 8u));
  assert(capture128First == 0xFC00u);
  assert(capture128Last == 0x8000u); // opaque backdrop at the far corner

  // Source B can read an LCDC-mapped VRAM bank independently of the
  // destination bank selected by DISPCAPCNT.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000243u, 0x80u); // bank D -> LCDC
  bus.writeVramBankByte(2u, 0u, 0x1Fu);
  bus.writeVramBankByte(2u, 1u, 0x00u);
  bus.write32(NDSBus::Cpu::Arm9, 0x04000000u,
              (2u << 18u)); // source B bank C
  bus.write32(NDSBus::Cpu::Arm9, 0x04000064u,
              (1u << 31u) | (1u << 29u) | (3u << 16u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  const uint16_t routedSource =
      static_cast<uint16_t>(bus.readVramBankByte(3u, 0u) |
          (uint16_t{bus.readVramBankByte(3u, 1u)} << 8u));
  assert(routedSource == 0x001Fu);

  // Source mode 3 is reserved: it must not be interpreted as A+B or
  // overwrite the destination bank.
  bus.writeVramBankByte(2u, 0u, 0x34u);
  bus.writeVramBankByte(2u, 1u, 0x12u);
  bus.write32(NDSBus::Cpu::Arm9, 0x04000064u,
              (1u << 31u) | (3u << 29u) | (2u << 16u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(bus.readVramBankByte(2u, 0u) == 0x34u);
  assert(bus.readVramBankByte(2u, 1u) == 0x12u);
  assert((bus.read32(NDSBus::Cpu::Arm9, 0x04000064u) &
          (1u << 31u)) == 0u);

  // The preceding capture-routing case rewrites DISPCNT; restore OBJ
  // enable and 1D tile mapping before testing per-object mosaic.
  bus.write32(NDSBus::Cpu::Arm9, 0x04000000u, (1u << 12u) | (1u << 4u));
  // OBJ mosaic repeats the first source pixel across each horizontal block.
  bus.write16(NDSBus::Cpu::Arm9, 0x07000000u, 1u << 12u);
  bus.write16(NDSBus::Cpu::Arm9, 0x0400004Cu, 1u << 8u); // OBJ 2x1
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[1] == 0xFF0000FFu);
  assert(frame[2] == 0xFF0000FFu);
  bus.write16(NDSBus::Cpu::Arm9, 0x07000000u, 0u);
  bus.write16(NDSBus::Cpu::Arm9, 0x0400004Cu, 0u);

  // WIN0 allows BG0 but excludes OBJ inside its one-pixel region; outside
  // WIN0, WINOUT allows OBJ and suppresses BG0.
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              (1u << 13u) | (1u << 12u) | (1u << 8u) | (1u << 4u));
  bus.write16(NDSBus::Cpu::Arm9, 0x04000040u, 0x0001u); // x=[0,1)
  bus.write16(NDSBus::Cpu::Arm9, 0x04000044u, 0x0001u); // y=[0,1)
  bus.write16(NDSBus::Cpu::Arm9, 0x04000048u, 0x0001u); // WIN0: BG0 only
  bus.write16(NDSBus::Cpu::Arm9, 0x0400004Au, 0x0010u); // Outside: OBJ only
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);
  assert(frame[1] == 0xFF0000FFu);

  // OBJ-window sprites select WINOUT's high-byte mask without drawing color.
  bus.write16(NDSBus::Cpu::Arm9, 0x07000000u, 0x0800u); // OBJ 0 window mode
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              (1u << 15u) | (1u << 12u) | (1u << 8u));
  bus.write16(NDSBus::Cpu::Arm9, 0x0400004Au, 0x0001u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);
  assert(frame[1] == 0xFF000000u);
  bus.write16(NDSBus::Cpu::Arm9, 0x07000000u, 0u);

  // Affine BG2 on engine A: identity matrix, 8bpp tile map and palette.
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              2u | (1u << 10u)); // mode 2, BG2 enabled
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Cu, 2u << 8u); // map at +0x1000
  bus.write8(NDSBus::Cpu::Arm9, 0x06001000u, 1u); // tile index 1
  bus.write8(NDSBus::Cpu::Arm9, 0x06000040u, 2u); // first 8bpp pixel
  bus.write16(NDSBus::Cpu::Arm9, 0x05000004u, 0x001Fu); // red palette entry 2
  bus.write16(NDSBus::Cpu::Arm9, 0x04000020u, 0x0100u); // PA = 1.0
  bus.write16(NDSBus::Cpu::Arm9, 0x04000026u, 0x0100u); // PD = 1.0
  bus.write32(NDSBus::Cpu::Arm9, 0x04000028u, 0u); // reference X
  bus.write32(NDSBus::Cpu::Arm9, 0x0400002Cu, 0u); // reference Y
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);

  // Clearing POWCNT1 bit 15 swaps the two physical screens.
  bus.write16(NDSBus::Cpu::Arm9, 0x04000304u, 0u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF00FF00u);
  assert(frame[NDSVideo::kScreenHeight * NDSVideo::kWidth] ==
         0xFFFF0000u);

  bus.write16(NDSBus::Cpu::Arm9, 0x04000304u, 0x8000u);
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
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[96u * NDSVideo::kWidth + 128u] == 0xFF0000FFu);

  // BG0's 3D source scrolls horizontally across a 512-pixel domain;
  // source coordinates 256-511 are transparent and BG0 ignores mosaic.
  bus.write16(NDSBus::Cpu::Arm9, 0x04000008u, 1u << 6u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000010u, 256u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[96u * NDSVideo::kWidth + 128u] == 0xFF000000u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000010u, 0u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000008u, 0u);
  // A triangle crossing the left clip plane must keep its visible portion.
  video.threeD().beginFrame();
  video.threeD().submitTriangle(
      {-1.5F, -0.8F, 0.5F, 1.0F}, {0.8F, -0.8F, 0.5F, 1.0F},
      {0.0F, 0.8F, 0.5F, 1.0F}, 0xFFFF0000u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[96u * NDSVideo::kWidth + 128u] == 0xFFFF0000u);

  // GX command FIFO: matrix mode/identity, color, polygon attributes,
  // BEGIN/END and packed VTX_16 parameters generate a visible triangle.
  video.threeD().beginFrame();
  assert(video.threeD().writeGxCommand(0x10u, 0u)); // projection matrix
  assert(video.threeD().writeGxCommand(0x15u, 0u)); // identity
  assert(video.threeD().writeGxCommand(0x10u, 1u)); // position matrix
  assert(video.threeD().writeGxCommand(0x15u, 0u));
  assert(video.threeD().writeGxCommand(0x20u, 0x03E0u)); // green
  assert(video.threeD().writeGxCommand(0x29u, 31u << 16u)); // opaque
  assert(video.threeD().writeGxCommand(0x40u, 0u)); // triangles
  const auto gxVertex = [&video](int16_t x, int16_t y, int16_t z) {
    const uint32_t xy = static_cast<uint16_t>(x * 256) |
                        (uint32_t{static_cast<uint16_t>(y * 256)} << 16u);
    assert(video.threeD().writeGxCommand(0x23u, xy));
    assert(video.threeD().writeGxCommand(0x23u,
                                         static_cast<uint16_t>(z * 256)));
  };
  gxVertex(-13, -13, 13);
  gxVertex(13, -13, 13);
  gxVertex(0, 13, 13);
  assert(video.threeD().writeGxCommand(0x41u, 0u));
  assert(video.threeD().gxFifoSize() == 14u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[96u * NDSVideo::kWidth + 128u] == 0xFF00FF00u);

  // MTX_LOAD_4x4 waits for all 16 words; VTX_10 and VTX_DIFF then
  // assemble a triangle using fixed-point coordinates.
  video.threeD().beginFrame();
  assert(video.threeD().writeGxCommand(0x10u, 0u));
  video.threeD().advanceCycles(1u);
  assert(video.threeD().writeGxCommand(0x16u, 4096u));
  video.threeD().render();
  assert(video.threeD().gxFifoSize() == 1u);
  const uint32_t identityTail[] = {
      0u, 0u, 0u, 0u, 4096u, 0u, 0u, 0u,
      0u, 4096u, 0u, 0u, 0u, 0u, 4096u};
  for (const uint32_t value : identityTail)
    assert(video.threeD().writeGxCommand(0x16u, value));
  assert(video.threeD().writeGxCommand(0x10u, 1u));
  assert(video.threeD().writeGxCommand(0x15u, 0u));
  assert(video.threeD().writeGxCommand(0x20u, 0x7C00u)); // blue
  assert(video.threeD().writeGxCommand(0x29u, 31u << 16u));
  assert(video.threeD().writeGxCommand(0x40u, 0u));
  const auto packVtx10 = [](int x, int y, int z) {
    return (static_cast<uint32_t>(x) & 0x3FFu) |
           ((static_cast<uint32_t>(y) & 0x3FFu) << 10u) |
           ((static_cast<uint32_t>(z) & 0x3FFu) << 20u);
  };
  // VTX_DIFF steps are at most 0.125, so scale the model by 16.
  for (unsigned axis = 0u; axis < 3u; ++axis)
    assert(video.threeD().writeGxCommand(0x1Bu, 16u * 4096u));
  assert(video.threeD().writeGxCommand(0x24u, packVtx10(-3, -3, 2)));
  assert(video.threeD().writeGxCommand(0x28u, 384u));  // +X
  assert(video.threeD().writeGxCommand(
      0x28u, (1024u - 192u) | (384u << 10u)));  // -X, +Y
  assert(video.threeD().writeGxCommand(0x41u, 0u));
  assert(video.threeD().writeGxCommand(0x50u, 0u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[96u * NDSVideo::kWidth + 128u] == 0xFF0000FFu);

  // The partial GX vertex commands preserve the omitted coordinate from the
  // previous object-space vertex (VTX_XY, VTX_XZ and VTX_YZ).
  video.threeD().beginFrame();
  assert(video.threeD().writeGxCommand(0x10u, 0u));
  assert(video.threeD().writeGxCommand(0x15u, 0u));
  assert(video.threeD().writeGxCommand(0x10u, 1u));
  assert(video.threeD().writeGxCommand(0x15u, 0u));
  assert(video.threeD().writeGxCommand(0x20u, 0x03E0u));
  assert(video.threeD().writeGxCommand(0x29u, 31u << 16u));
  assert(video.threeD().writeGxCommand(0x40u, 0u));
  const auto packXY = [](int16_t x, int16_t y) {
    return static_cast<uint16_t>(x * 256) |
           (uint32_t{static_cast<uint16_t>(y * 256)} << 16u);
  };
  assert(video.threeD().writeGxCommand(0x23u, packXY(-13, -13)));
  assert(video.threeD().writeGxCommand(0x23u, 13u * 256u));
  assert(video.threeD().writeGxCommand(0x25u, packXY(13, -13)));
  assert(video.threeD().writeGxCommand(0x25u, packXY(0, 13)));
  assert(video.threeD().writeGxCommand(0x23u, packXY(-13, -13)));
  assert(video.threeD().writeGxCommand(0x23u, 13u * 256u));
  assert(video.threeD().writeGxCommand(0x26u, packXY(13, 13)));
  assert(video.threeD().writeGxCommand(0x27u, packXY(13, 13)));
  assert(video.threeD().writeGxCommand(0x41u, 0u));
  assert(video.threeD().writeGxCommand(0x50u, 0u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[96u * NDSVideo::kWidth + 128u] == 0xFF00FF00u);
  assert(frame[96u * NDSVideo::kWidth + 180u] == 0xFF00FF00u);

  // GX VIEWPORT maps normalized coordinates into the programmed rectangle.
  video.threeD().beginFrame();
  assert(video.threeD().writeGxCommand(0x60u, 0x8FBF3040u));
  assert(video.threeD().writeGxCommand(0x10u, 0u));
  assert(video.threeD().writeGxCommand(0x15u, 0u));
  assert(video.threeD().writeGxCommand(0x10u, 1u));
  assert(video.threeD().writeGxCommand(0x15u, 0u));
  assert(video.threeD().writeGxCommand(0x20u, 0x001Fu)); // red
  assert(video.threeD().writeGxCommand(0x29u, 31u << 16u));
  assert(video.threeD().writeGxCommand(0x40u, 0u));
  gxVertex(-13, -13, 13);
  gxVertex(13, -13, 13);
  gxVertex(0, 13, 13);
  assert(video.threeD().writeGxCommand(0x41u, 0u));
  assert(video.threeD().writeGxCommand(0x50u, 0u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[96u * NDSVideo::kWidth + 128u] == 0xFFFF0000u);
  assert(frame[96u * NDSVideo::kWidth + 32u] == 0xFF000000u);

  // Modes 3-5 use the documented BG2/BG3 layer combinations. BG3 is an
  // extended affine layer: tiled 8bpp, indexed bitmap, and direct-color bitmap.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000240u, 0x81u); // VRAM A -> BG
  bus.write16(NDSBus::Cpu::Arm9, 0x05000002u, 0x001Fu); // palette 1 red
  bus.write16(NDSBus::Cpu::Arm9, 0x05000004u, 0x03E0u); // palette 2 green
  bus.write16(NDSBus::Cpu::Arm9, 0x05000006u, 0x7C00u); // palette 3 blue
  bus.write16(NDSBus::Cpu::Arm9, 0x04000030u, 0x0100u); // BG3 PA
  bus.write16(NDSBus::Cpu::Arm9, 0x04000032u, 0u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000034u, 0u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000036u, 0x0100u); // BG3 PD
  bus.write32(NDSBus::Cpu::Arm9, 0x04000038u, 0u);
  bus.write32(NDSBus::Cpu::Arm9, 0x0400003Cu, 0u);
  bus.write16(NDSBus::Cpu::Arm9, 0x06004000u, 1u); // BG3 map -> tile 1
  bus.write8(NDSBus::Cpu::Arm9, 0x06000040u, 3u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              3u | (1u << 11u)); // mode 3: BG3 extended affine
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Eu, 1u << 8u); // tiled extended BG
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF0000FFu);

  // In mode 3 BG2 remains a text layer (BG3 is extended affine).
  // Exercise its independent map, 8bpp tile and palette path.
  bus.write32(NDSBus::Cpu::Arm9, 0x04000000u, 3u | (1u << 10u));
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Cu,
              (1u << 8u) | (1u << 7u));
  bus.write16(NDSBus::Cpu::Arm9, 0x06000800u, 1u);
  bus.write8(NDSBus::Cpu::Arm9, 0x06000040u, 3u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF0000FFu);

  // Mode 3 BG3 indexed bitmap uses the 16 KiB screen-base address.
  // Disable the BG2 text layer from the preceding mode-3 BG2 fixture.
  bus.write32(NDSBus::Cpu::Arm9, 0x04000000u, 3u | (1u << 11u));
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Eu,
              (1u << 8u) | (1u << 7u));
  bus.write8(NDSBus::Cpu::Arm9, 0x06004000u, 1u);
  bus.write8(NDSBus::Cpu::Arm9, 0x06004001u, 2u);
  bus.write8(NDSBus::Cpu::Arm9, 0x06004002u, 3u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);
  assert(frame[1] == 0xFF00FF00u);
  assert(frame[2] == 0xFF0000FFu);

  // BG mosaic quantizes extended affine bitmap sampling in screen space.
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Eu,
              (1u << 8u) | (1u << 7u) | (1u << 6u));
  bus.write16(NDSBus::Cpu::Arm9, 0x0400004Cu, 1u); // 2x1 BG mosaic
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);
  assert(frame[1] == 0xFFFF0000u);
  assert(frame[2] == 0xFF0000FFu);
  bus.write16(NDSBus::Cpu::Arm9, 0x0400004Cu, 0u);

  // Direct-color extended affine BG pixels use bit 15 as the opacity flag.
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Eu,
              (1u << 8u) | (1u << 7u) | (1u << 2u));
  bus.write16(NDSBus::Cpu::Arm9, 0x06004000u, 0x801Fu);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);
  bus.write16(NDSBus::Cpu::Arm9, 0x06004000u, 0x001Fu);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF000000u);

  // Mode 4 BG2 remains a regular affine layer; mode 5 BG2 is extended affine.
  bus.write16(NDSBus::Cpu::Arm9, 0x04000020u, 0x0100u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000022u, 0u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000024u, 0u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000026u, 0x0100u);
  bus.write32(NDSBus::Cpu::Arm9, 0x04000028u, 0u);
  bus.write32(NDSBus::Cpu::Arm9, 0x0400002Cu, 0u);
  bus.write8(NDSBus::Cpu::Arm9, 0x06000800u, 1u); // affine BG2 map
  bus.write8(NDSBus::Cpu::Arm9, 0x06000040u, 1u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              4u | (1u << 10u)); // mode 4: BG2 affine
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Cu, 1u << 8u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              5u | (1u << 10u)); // mode 5: BG2 extended affine
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Cu,
              (1u << 8u) | (1u << 7u) | (1u << 2u));
  bus.write16(NDSBus::Cpu::Arm9, 0x06004000u, 0x801Fu);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);

  // Main-engine mode 6 exposes BG2 as a large 256-color bitmap; screen base
  // is ignored and the first pixel is read directly from the 2D VRAM space.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000240u, 0x81u);
  bus.write8(NDSBus::Cpu::Arm9, 0x06000000u, 3u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              6u | (1u << 3u) | (1u << 8u) | (1u << 10u));
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Cu, 0u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF0000FFu);

  // Engine-A BG0 8bpp tiles can select the extended palette in VRAM E.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000244u, 0x80u);   // E -> LCDC
  bus.write16(NDSBus::Cpu::Arm9, 0x06880006u, 0x7C1Fu);  // slot 0: magenta
  bus.write16(NDSBus::Cpu::Arm9, 0x06884006u, 0x03E0u);  // slot 2: green
  bus.write8(NDSBus::Cpu::Arm9, 0x04000244u, 0x84u);
  bus.write32(NDSBus::Cpu::Arm9, 0x04000000u,
              (1u << 30u) | (1u << 8u));  // extended BG palettes enabled
  bus.write16(NDSBus::Cpu::Arm9, 0x04000008u, (1u << 7u) | (1u << 8u));
  bus.write16(NDSBus::Cpu::Arm9, 0x06000800u, 1u);
  bus.write8(NDSBus::Cpu::Arm9, 0x06000040u, 3u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF00FFu);

  // BG0CNT bit 13 selects extended palette slot 2 for BG0.
  bus.write16(NDSBus::Cpu::Arm9, 0x04000008u,
              (1u << 13u) | (1u << 7u) | (1u << 8u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF00FF00u);

  // DISPCNT bits 24-26 move the engine-A character base in 64 KiB steps.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000243u, 0x89u);  // D -> BG at +0x20000
  bus.write8(NDSBus::Cpu::Arm9, 0x06020040u, 3u);
  bus.write8(NDSBus::Cpu::Arm9, 0x06000040u, 0u);
  bus.write32(NDSBus::Cpu::Arm9, 0x04000000u,
              (2u << 24u) | (1u << 30u) | (1u << 8u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF00FF00u);
  bus.write8(NDSBus::Cpu::Arm9, 0x04000243u, 0u);

  // 8bpp OBJ can read its extended palette from VRAM F when DISPCNT bit 31
  // is enabled. Map A for OBJ tile data and F for the extended palette.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000240u, 0x82u);
  bus.write8(NDSBus::Cpu::Arm9, 0x04000245u, 0x80u);
  bus.write16(NDSBus::Cpu::Arm9, 0x06890006u, 0x7C00u);
  bus.write8(NDSBus::Cpu::Arm9, 0x04000245u, 0x95u);
  bus.write8(NDSBus::Cpu::Arm9, 0x06400000u, 3u); // OBJ tile 0
  bus.write16(NDSBus::Cpu::Arm9, 0x07000000u, 1u << 13u);
  bus.write16(NDSBus::Cpu::Arm9, 0x07000002u, 4u);
  bus.write16(NDSBus::Cpu::Arm9, 0x07000004u, 0u);
  bus.write32(NDSBus::Cpu::Arm9, 0x04000000u,
              (1u << 31u) | (1u << 12u) | (1u << 4u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[4] == 0xFF0000FFu);

  // Zeroed OAM entries are visible 8x8 sprites; disable all but OBJ 0.
  for (uint32_t i = 1u; i < 128u; ++i)
    bus.write16(NDSBus::Cpu::Arm9, 0x07000000u + i * 8u, 0x0200u);

  // Bitmap OBJ mode reads direct-color RGB555 pixels from OBJ VRAM.
  // Bank A is mapped to engine-A OBJ memory; ATTR2 carries bitmap alpha.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000240u, 0x82u);
  bus.write16(NDSBus::Cpu::Arm9, 0x06400000u, 0x801Fu); // opaque red
  bus.write16(NDSBus::Cpu::Arm9, 0x06400002u, 0x03E0u); // transparent green
  bus.write16(NDSBus::Cpu::Arm9, 0x07000000u, 3u << 10u); // bitmap OBJ, 8x8
  bus.write16(NDSBus::Cpu::Arm9, 0x07000002u, 0u);
  bus.write16(NDSBus::Cpu::Arm9, 0x07000004u, 15u << 12u); // alpha coefficient
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              (1u << 12u) | (2u << 5u)); // OBJ + 1D bitmap mapping
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);
  assert(frame[1] == 0xFF000000u);

  // Bitmap OBJ ATTR2 alpha is the source coefficient when alpha blending
  // targets the backdrop; half strength over black yields half-intensity red.
  bus.write16(NDSBus::Cpu::Arm9, 0x07000004u, 8u << 12u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000050u,
              (1u << 6u) | (1u << 4u) | (1u << 13u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF7F0000u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000050u, 0u);

  // BLDCNT brightness-up/down affects only selected first-target BG layers.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000240u, 0x81u); // restore bank A to BG
  bus.write16(NDSBus::Cpu::Arm9, 0x04000000u,
              3u | (1u << 11u)); // mode 3: BG3 extended affine
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Eu,
              (1u << 8u) | (1u << 7u) | (1u << 2u));
  bus.write16(NDSBus::Cpu::Arm9, 0x06004000u, 0x801Fu); // opaque red
  bus.write16(NDSBus::Cpu::Arm9, 0x04000050u,
              (2u << 6u) | (1u << 3u)); // brighten, BG3 first target
  bus.write16(NDSBus::Cpu::Arm9, 0x04000054u, 8u); // half strength
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF7F7Fu);
  // Disabling BG3 as a first target restores the unmodified RGB555 color.
  bus.write16(NDSBus::Cpu::Arm9, 0x04000050u, 2u << 6u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFF0000u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000050u,
              (3u << 6u) | (1u << 3u)); // darken BG3
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF800000u);

  // MASTER_BRIGHT fades each engine's final output.
  bus.write16(NDSBus::Cpu::Arm9, 0x04000050u, 0u);
  bus.write16(NDSBus::Cpu::Arm9, 0x0400006Cu, (1u << 14u) | 16u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFFFFFFFFu);
  bus.write16(NDSBus::Cpu::Arm9, 0x0400006Cu, (2u << 14u) | 16u);
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF000000u);

  // Engine B extended direct-color BG3 supports the 256x256 bitmap
  // layout, but must not wrap larger 512x512 coordinates into its 128 KiB
  // BG address window.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000248u, 0x81u); // VRAM H -> engine B BG
  bus.write16(NDSBus::Cpu::Arm9, 0x04001030u, 0x0100u); // BG3 PA
  bus.write16(NDSBus::Cpu::Arm9, 0x04001036u, 0x0100u); // BG3 PD
  bus.write32(NDSBus::Cpu::Arm9, 0x04001038u, 0u);
  bus.write32(NDSBus::Cpu::Arm9, 0x0400103Cu, 0u);
  bus.write16(NDSBus::Cpu::Arm9, 0x06200000u, 0x801Fu);
  bus.write32(NDSBus::Cpu::Arm9, 0x04001000u, 3u | (1u << 11u));
  bus.write16(NDSBus::Cpu::Arm9, 0x0400100Eu,
              (1u << 14u) | (1u << 7u) | (1u << 2u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[NDSVideo::kScreenHeight * NDSVideo::kWidth] ==
         0xFFFF0000u);
  bus.write16(NDSBus::Cpu::Arm9, 0x0400100Eu,
              (3u << 14u) | (1u << 7u) | (1u << 2u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[(NDSVideo::kFrameHeight - 1u) * NDSVideo::kWidth + 255u] ==
         0xFF000000u);

  // Engine B mode 3 BG2 is also a text layer, with independent VRAM
  // and palette routing (it is not an extended-affine BG in this mode).
  bus.write16(NDSBus::Cpu::Arm9, 0x0400100Cu,
              (1u << 8u) | (1u << 7u));
  bus.write16(NDSBus::Cpu::Arm9, 0x06200800u, 1u);
  bus.write8(NDSBus::Cpu::Arm9, 0x06200040u, 3u);
  bus.write16(NDSBus::Cpu::Arm9, 0x05000406u, 0x7C00u);
  bus.write32(NDSBus::Cpu::Arm9, 0x04001000u, 3u | (1u << 10u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[NDSVideo::kScreenHeight * NDSVideo::kWidth] ==
         0xFF0000FFu);

  // Alpha blending uses the immediately underlying visible BG as the
  // second target, not an arbitrary enabled BLDCNT bit.
  bus.write8(NDSBus::Cpu::Arm9, 0x04000240u, 0x81u); // A -> engine A BG
  bus.write16(NDSBus::Cpu::Arm9, 0x05000002u, 0x001Fu); // BG0 palette 1 red
  bus.write16(NDSBus::Cpu::Arm9, 0x05000022u, 0x7C00u); // BG1 bank 1 blue
  bus.write16(NDSBus::Cpu::Arm9, 0x04000008u, 1u << 8u); // BG0 map +0x800
  bus.write16(NDSBus::Cpu::Arm9, 0x0400000Au,
              (2u << 8u) | 1u); // BG1 map +0x1000, priority 1
  bus.write16(NDSBus::Cpu::Arm9, 0x06000800u, 1u);
  bus.write16(NDSBus::Cpu::Arm9, 0x06001000u, (1u << 12u) | 1u);
  bus.write8(NDSBus::Cpu::Arm9, 0x06000020u, 0x01u);
  bus.write32(NDSBus::Cpu::Arm9, 0x04000000u,
              1u | (1u << 8u) | (1u << 9u));
  bus.write16(NDSBus::Cpu::Arm9, 0x04000050u,
              (1u << 6u) | 1u | (1u << 9u));
  bus.write16(NDSBus::Cpu::Arm9, 0x04000052u, 8u | (8u << 8u));
  video.threeD().advanceCycles(100000u);
  video.threeD().onVBlank();
  video.renderFrame(bus, frame);
  assert(frame[0] == 0xFF7F007Fu);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000050u, 0u);

  return 0;
}

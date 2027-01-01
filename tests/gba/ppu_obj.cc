#include <array>
#include <cstdint>
#include <iostream>

#include "emulators/bus/gba_bus/GBABus.hh"
#include "emulators/ppu/gba_ppu/GBAPPU.hh"

namespace {
constexpr uint32_t kDispcnt = 0x04000000u;
constexpr uint32_t kWin0H = 0x04000040u;
constexpr uint32_t kWin0V = 0x04000044u;
constexpr uint32_t kWinIn = 0x04000048u;
constexpr uint32_t kWinOut = 0x0400004Au;
constexpr uint32_t kMosaic = 0x0400004Cu;
constexpr uint32_t kPalette = 0x05000000u;
constexpr uint32_t kVramObj = 0x06010000u;
constexpr uint32_t kOam = 0x07000000u;
constexpr unsigned kLine = 20;
constexpr unsigned kX = 30;

void disableAllObjects(GBABus& bus) {
  for (unsigned i = 0; i < 128; ++i) {
    bus.write16(kOam + i * 8u, 0x0200u);
    bus.write16(kOam + i * 8u + 2u, 0);
    bus.write16(kOam + i * 8u + 4u, 0);
    bus.write16(kOam + i * 8u + 6u, 0);
  }
}

void setupSprite(GBABus& bus, unsigned x = kX, unsigned y = kLine) {
  // 8x8, regular, 4bpp OBJ, tile 0, priority 0, palette bank 0.
  bus.write16(kOam, static_cast<uint16_t>(y));
  bus.write16(kOam + 2u, static_cast<uint16_t>(x));
  bus.write16(kOam + 4u, 0);
  // Fill tile 0 with palette index 1 in both nibbles.
  for (unsigned i = 0; i < 32; ++i) bus.write8(kVramObj + i, 0x11u);
  // Bright red OBJ palette entry 1.
  bus.write16(kPalette + 0x202u, 0x001Fu);
}

bool isRed(const uint8_t* fb, unsigned x, unsigned y) {
  const std::size_t p = (static_cast<std::size_t>(y) * GBAPPU::kWidth + x) * 4u;
  return fb[p] > 200 && fb[p + 1u] < 40 && fb[p + 2u] < 40 &&
         fb[p + 3u] == 0xFF;
}

int fail(const char* message) {
  std::cerr << "gba.ppu_obj: " << message << '\n';
  return 1;
}
}  // namespace

int main() {
  // Basic OBJ visibility and clipping to the selected scanline.
  {
    GBABus bus;
    disableAllObjects(bus);
    setupSprite(bus);
    bus.write16(kDispcnt, 0x1040u);  // OBJ enabled, 1D tile mapping.
    GBAPPU ppu(bus);
    ppu.renderScanline(kLine);
    if (!isRed(ppu.framebuffer(), kX, kLine))
      return fail("enabled 4bpp OBJ pixel was not rendered");
    if (isRed(ppu.framebuffer(), kX, kLine - 1u))
      return fail("OBJ leaked into the preceding scanline");
    if (isRed(ppu.framebuffer(), kX + 8u, kLine))
      return fail("OBJ leaked beyond its 8-pixel width");
  }

  // OBJ enable bit must gate the entire OBJ layer.
  {
    GBABus bus;
    disableAllObjects(bus);
    setupSprite(bus);
    bus.write16(kDispcnt, 0x0040u);  // 1D mapping, OBJ disabled.
    GBAPPU ppu(bus);
    ppu.renderScanline(kLine);
    if (isRed(ppu.framebuffer(), kX, kLine))
      return fail("OBJ rendered while DISPCNT.OBJ was disabled");
  }

  // WIN0 can explicitly mask OBJ while leaving the rest of the display active.
  {
    GBABus bus;
    disableAllObjects(bus);
    setupSprite(bus);
    bus.write16(kDispcnt, 0x3040u);  // OBJ + WIN0 + 1D mapping.
    bus.write16(kWin0H, static_cast<uint16_t>((kX << 8u) | (kX + 8u)));
    bus.write16(kWin0V,
                static_cast<uint16_t>((kLine << 8u) | (kLine + 1u)));
    bus.write16(kWinIn, 0x000Fu);   // WIN0: BG0-3, no OBJ.
    bus.write16(kWinOut, 0x003Fu);  // Outside: all layers.
    GBAPPU ppu(bus);
    ppu.renderScanline(kLine);
    if (isRed(ppu.framebuffer(), kX, kLine))
      return fail("OBJ ignored the WIN0 OBJ mask");
  }

  // Rendering a scanline in two adjacent segments must preserve OBJ pixels.
  {
    GBABus bus;
    disableAllObjects(bus);
    setupSprite(bus);
    bus.write16(kDispcnt, 0x1040u);
    GBAPPU whole(bus);
    GBAPPU segmented(bus);
    whole.renderScanline(kLine);
    segmented.renderSegment(kLine, 0, 120);
    segmented.renderSegment(kLine, 120, GBAPPU::kWidth);
    const auto* expected = whole.framebuffer();
    const auto* actual = segmented.framebuffer();
    for (unsigned x = 0; x < GBAPPU::kWidth; ++x) {
      const std::size_t p =
          (static_cast<std::size_t>(kLine) * GBAPPU::kWidth + x) * 4u;
      for (unsigned channel = 0; channel < 4; ++channel)
        if (expected[p + channel] != actual[p + channel])
          return fail("segmented rendering differs from full scanline");
    }
  }

  // OBJ pixels must remain transparent when their texel index is zero.
  {
    GBABus bus;
    disableAllObjects(bus);
    setupSprite(bus);
    for (unsigned i = 0; i < 32; ++i) bus.write8(kVramObj + i, 0);
    bus.write16(kDispcnt, 0x1040u);
    GBAPPU ppu(bus);
    ppu.renderScanline(kLine);
    if (isRed(ppu.framebuffer(), kX, kLine))
      return fail("transparent OBJ texel was rendered");
  }

  return 0;
}

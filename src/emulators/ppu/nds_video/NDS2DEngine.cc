#include "emulators/ppu/nds_video/NDS2DEngine.hh"

#include "emulators/bus/nds_bus/NDSBus.hh"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace {
constexpr uint32_t kScreenWidth = 256u;
constexpr uint32_t kScreenHeight = 192u;

uint32_t expandColor(uint16_t color) {
  const uint32_t red = color & 0x1Fu;
  const uint32_t green = (color >> 5u) & 0x1Fu;
  const uint32_t blue = (color >> 10u) & 0x1Fu;
  return 0xFF000000u | ((red * 255u / 31u) << 16u) |
         ((green * 255u / 31u) << 8u) | (blue * 255u / 31u);
}
}  // namespace

uint32_t NDS2DEngine::paletteColor(const NDSBus& bus,
                                  std::size_t paletteOffset) const {
  const uint16_t color = static_cast<uint16_t>(
      bus.readPaletteByte(paletteOffset) |
      (uint16_t{bus.readPaletteByte(paletteOffset + 1u)} << 8u));
  return expandColor(color);
}

bool NDS2DEngine::sampleTextBackground(const NDSBus& bus, unsigned bg,
                                       unsigned line, unsigned x,
                                       uint32_t& color) const {
  const uint32_t ioBase = engineB_ ? 0x04001000u : 0x04000000u;
  const uint16_t control = bus.read16(NDSBus::Cpu::Arm9,
                                      ioBase + 0x08u + bg * 2u);
  const uint16_t scrollX = bus.read16(NDSBus::Cpu::Arm9,
                                      ioBase + 0x10u + bg * 4u) & 0x01FFu;
  const uint16_t scrollY = bus.read16(NDSBus::Cpu::Arm9,
                                      ioBase + 0x12u + bg * 4u) & 0x01FFu;

  const unsigned size = (control >> 14u) & 0x3u;
  const unsigned width = (size & 1u) != 0u ? 512u : 256u;
  const unsigned height = (size & 2u) != 0u ? 512u : 256u;
  const unsigned sourceX = (x + scrollX) & (width - 1u);
  const unsigned sourceY = (line + scrollY) & (height - 1u);
  const unsigned tileX = sourceX >> 3u;
  const unsigned tileY = sourceY >> 3u;

  const uint32_t screenBase = ((control >> 8u) & 0x1Fu) * 0x800u;
  const uint32_t charBase = ((control >> 2u) & 0xFu) * 0x4000u;
  const unsigned screenBlocksWide = width / 256u;
  const unsigned screenBlock = (tileX / 32u) +
                               (tileY / 32u) * screenBlocksWide;
  const uint32_t mapAddress =
      (engineB_ ? NDSBus::kBgVramBBase : NDSBus::kBgVramBase) +
      screenBase + screenBlock * 0x800u +
      ((tileY & 31u) * 32u + (tileX & 31u)) * 2u;
  const uint16_t entry = bus.read16(NDSBus::Cpu::Arm9, mapAddress);
  const unsigned tile = entry & 0x03FFu;
  unsigned pixelX = sourceX & 7u;
  unsigned pixelY = sourceY & 7u;
  if ((entry & (1u << 10u)) != 0u) pixelX = 7u - pixelX;
  if ((entry & (1u << 11u)) != 0u) pixelY = 7u - pixelY;

  const bool color256 = (control & (1u << 7u)) != 0u;
  const uint32_t tileAddress = charBase + tile * (color256 ? 64u : 32u);
  const uint32_t pixelAddress =
      (engineB_ ? NDSBus::kBgVramBBase : NDSBus::kBgVramBase) +
      tileAddress + pixelY * (color256 ? 8u : 4u) +
      (color256 ? pixelX : pixelX / 2u);
  const uint8_t packed = bus.read8(NDSBus::Cpu::Arm9, pixelAddress);
  const unsigned paletteIndex =
      color256 ? packed : ((pixelX & 1u) != 0u ? packed >> 4u : packed & 0xFu);
  if (paletteIndex == 0u) return false;

  const std::size_t paletteBase = engineB_ ? 0x400u : 0u;
  const std::size_t paletteOffset =
      paletteBase + (color256 ? paletteIndex * 2u
                              : (((entry >> 12u) & 0xFu) * 32u +
                                 paletteIndex * 2u));
  color = paletteColor(bus, paletteOffset);
  return true;
}

void NDS2DEngine::renderScanline(const NDSBus& bus, unsigned line,
                                 Scanline& output) const {
  const uint32_t ioBase = engineB_ ? 0x04001000u : 0x04000000u;
  const uint16_t displayControl =
      bus.read16(NDSBus::Cpu::Arm9, ioBase);
  if (line >= kScreenHeight) {
    output.fill(0xFF000000u);
    return;
  }
  if ((displayControl & (1u << 7u)) != 0u) {
    output.fill(0xFFFFFFFFu);
    return;
  }

  const std::size_t paletteBase = engineB_ ? 0x400u : 0u;
  const uint32_t backdrop = paletteColor(bus, paletteBase);
  output.fill(backdrop);
  if (((displayControl >> 16u) & 0x3u) != 0u) return;

  struct Layer {
    unsigned index;
    unsigned priority;
  };
  std::array<Layer, 4> layers{};
  unsigned layerCount = 0u;
  for (unsigned bg = 0; bg < 4u; ++bg) {
    if ((displayControl & (1u << (8u + bg))) == 0u) continue;
    const uint16_t control = bus.read16(
        NDSBus::Cpu::Arm9, ioBase + 0x08u + bg * 2u);
    layers[layerCount++] = {bg, control & 0x3u};
  }
  std::stable_sort(layers.begin(), layers.begin() + layerCount,
                   [](const Layer& lhs, const Layer& rhs) {
                     return lhs.priority < rhs.priority ||
                            (lhs.priority == rhs.priority &&
                             lhs.index < rhs.index);
                   });

  for (unsigned x = 0; x < kScreenWidth; ++x) {
    for (unsigned layer = 0; layer < layerCount; ++layer) {
      uint32_t color = backdrop;
      if (sampleTextBackground(bus, layers[layer].index, line, x, color)) {
        output[x] = color;
        break;
      }
    }
  }
}

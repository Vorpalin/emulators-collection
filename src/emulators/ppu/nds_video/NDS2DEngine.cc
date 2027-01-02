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

uint32_t NDS2DEngine::screenBaseOffset(const NDSBus& bus) const {
  if (engineB_) return 0u;
  return ((bus.read32(NDSBus::Cpu::Arm9, 0x04000000u) >> 27u) & 7u) * 0x10000u;
}

uint32_t NDS2DEngine::characterBaseOffset(const NDSBus& bus) const {
  if (engineB_) return 0u;
  return ((bus.read32(NDSBus::Cpu::Arm9, 0x04000000u) >> 24u) & 7u) * 0x10000u;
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

  const uint32_t screenBase = ((control >> 8u) & 0x1Fu) * 0x800u +
      screenBaseOffset(bus);
  const uint32_t charBase = ((control >> 2u) & 0xFu) * 0x4000u +
      characterBaseOffset(bus);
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

  const uint32_t displayControl =
      bus.read32(NDSBus::Cpu::Arm9, ioBase);
  if (color256 && (displayControl & (1u << 30u)) != 0u) {
    // DISPCNT bit 30 enables extended BG palettes. BG0 uses slot 0 or 2 and
    // BG1 uses slot 1 or 3 (BGxCNT bit 13); BG2/BG3 use slots 2/3.
    const unsigned paletteSlot =
        bg + ((control & (1u << 13u)) != 0u && bg < 2u ? 2u : 0u);
    const std::size_t offset = paletteIndex * 2u;
    const uint16_t extended = static_cast<uint16_t>(
        bus.readExtendedPaletteByte(engineB_, false, paletteSlot, offset) |
        (uint16_t{bus.readExtendedPaletteByte(engineB_, false, paletteSlot,
                                               offset + 1u)} << 8u));
    color = expandColor(extended);
  } else {
    const std::size_t paletteBase = engineB_ ? 0x400u : 0u;
    const std::size_t paletteOffset =
        paletteBase + (color256 ? paletteIndex * 2u
                                : (((entry >> 12u) & 0xFu) * 32u +
                                   paletteIndex * 2u));
    color = paletteColor(bus, paletteOffset);
  }
  return true;
}

bool NDS2DEngine::sampleAffineBackground(const NDSBus& bus, unsigned bg,
                                          unsigned line, unsigned x,
                                          uint32_t& color) const {
  if (bg < 2u || bg > 3u) return false;
  const uint32_t ioBase = engineB_ ? 0x04001000u : 0x04000000u;
  const uint16_t control = bus.read16(
      NDSBus::Cpu::Arm9, ioBase + 0x08u + bg * 2u);
  const unsigned sizeCode = (control >> 14u) & 3u;
  const unsigned dimension = 128u << sizeCode;
  const uint32_t mapBase = ((control >> 8u) & 0x1Fu) * 0x800u +
      screenBaseOffset(bus);
  const uint32_t characterBase = ((control >> 2u) & 0xFu) * 0x4000u +
      characterBaseOffset(bus);
  const uint32_t matrixBase = 0x20u + (bg - 2u) * 0x10u;
  const auto readSigned16 = [&bus, ioBase](uint32_t offset) {
    return static_cast<int32_t>(static_cast<int16_t>(
        bus.read16(NDSBus::Cpu::Arm9, ioBase + offset)));
  };
  const auto readReference = [&bus, ioBase](uint32_t offset) {
    uint32_t value = bus.read32(NDSBus::Cpu::Arm9, ioBase + offset) & 0x0FFFFFFFu;
    if ((value & 0x08000000u) != 0u) value |= 0xF0000000u;
    return static_cast<int64_t>(static_cast<int32_t>(value));
  };
  const int64_t pa = readSigned16(matrixBase);
  const int64_t pb = readSigned16(matrixBase + 2u);
  const int64_t pc = readSigned16(matrixBase + 4u);
  const int64_t pd = readSigned16(matrixBase + 6u);
  const int64_t referenceX = readReference(matrixBase + 8u);
  const int64_t referenceY = readReference(matrixBase + 12u);
  const int64_t fixedX = referenceX + pb * line + pa * x;
  const int64_t fixedY = referenceY + pd * line + pc * x;
  const auto floorPixel = [](int64_t fixed) {
    return fixed >= 0 ? fixed / 256 : -((-fixed + 255) / 256);
  };
  int64_t sourceX = floorPixel(fixedX);
  int64_t sourceY = floorPixel(fixedY);
  const bool wrap = (control & (1u << 13u)) != 0u;
  if (wrap) {
    sourceX = (sourceX % dimension + dimension) % dimension;
    sourceY = (sourceY % dimension + dimension) % dimension;
  } else if (sourceX < 0 || sourceY < 0 ||
             sourceX >= dimension || sourceY >= dimension) {
    return false;
  }

  const unsigned tileX = static_cast<unsigned>(sourceX) >> 3u;
  const unsigned tileY = static_cast<unsigned>(sourceY) >> 3u;
  const uint32_t mapAddress =
      (engineB_ ? NDSBus::kBgVramBBase : NDSBus::kBgVramBase) +
      mapBase + tileY * (dimension / 8u) + tileX;
  const unsigned tile = bus.read8(NDSBus::Cpu::Arm9, mapAddress);
  const uint32_t pixelAddress =
      (engineB_ ? NDSBus::kBgVramBBase : NDSBus::kBgVramBase) +
      characterBase + tile * 64u +
      (static_cast<unsigned>(sourceY) & 7u) * 8u +
      (static_cast<unsigned>(sourceX) & 7u);
  const unsigned paletteIndex =
      bus.read8(NDSBus::Cpu::Arm9, pixelAddress);
  if (paletteIndex == 0u) return false;
  const std::size_t paletteBase = engineB_ ? 0x400u : 0u;
  color = paletteColor(bus, paletteBase + paletteIndex * 2u);
  return true;
}

bool NDS2DEngine::sampleExtendedAffineBackground(
    const NDSBus& bus, unsigned bg, unsigned line, unsigned x,
    uint32_t& color) const {
  if (bg < 2u || bg > 3u) return false;
  const uint32_t ioBase = engineB_ ? 0x04001000u : 0x04000000u;
  const uint32_t displayControl =
      bus.read32(NDSBus::Cpu::Arm9, ioBase);
  const uint16_t control = bus.read16(
      NDSBus::Cpu::Arm9, ioBase + 0x08u + bg * 2u);
  const unsigned sizeCode = (control >> 14u) & 3u;
  const bool bitmap = (control & (1u << 7u)) != 0u;
  const bool directColor = bitmap && (control & (1u << 2u)) != 0u;

  unsigned width = 128u << sizeCode;
  unsigned height = width;
  if (bitmap) {
    constexpr std::array<unsigned, 4> widths{128u, 256u, 512u, 512u};
    constexpr std::array<unsigned, 4> heights{128u, 256u, 256u, 512u};
    width = widths[sizeCode];
    height = heights[sizeCode];
  }

  const uint32_t matrixBase = 0x20u + (bg - 2u) * 0x10u;
  const auto readSigned16 = [&bus, ioBase](uint32_t offset) {
    return static_cast<int32_t>(static_cast<int16_t>(
        bus.read16(NDSBus::Cpu::Arm9, ioBase + offset)));
  };
  const auto readReference = [&bus, ioBase](uint32_t offset) {
    uint32_t value =
        bus.read32(NDSBus::Cpu::Arm9, ioBase + offset) & 0x0FFFFFFFu;
    if ((value & 0x08000000u) != 0u) value |= 0xF0000000u;
    return static_cast<int64_t>(static_cast<int32_t>(value));
  };
  const int64_t pa = readSigned16(matrixBase);
  const int64_t pb = readSigned16(matrixBase + 2u);
  const int64_t pc = readSigned16(matrixBase + 4u);
  const int64_t pd = readSigned16(matrixBase + 6u);
  const int64_t referenceX = readReference(matrixBase + 8u);
  const int64_t referenceY = readReference(matrixBase + 12u);
  const int64_t fixedX = referenceX + pb * line + pa * x;
  const int64_t fixedY = referenceY + pd * line + pc * x;
  const auto floorPixel = [](int64_t fixed) {
    return fixed >= 0 ? fixed / 256 : -((-fixed + 255) / 256);
  };
  int64_t sourceX = floorPixel(fixedX);
  int64_t sourceY = floorPixel(fixedY);
  if ((control & (1u << 13u)) != 0u) {
    sourceX = (sourceX % width + width) % width;
    sourceY = (sourceY % height + height) % height;
  } else if (sourceX < 0 || sourceY < 0 ||
             sourceX >= width || sourceY >= height) {
    return false;
  }

  const uint32_t vramBase =
      engineB_ ? NDSBus::kBgVramBBase : NDSBus::kBgVramBase;
  const std::size_t pixelIndex =
      static_cast<std::size_t>(sourceY) * width +
      static_cast<std::size_t>(sourceX);
  uint32_t screenBase = ((control >> 8u) & 0x1Fu) * 0x4000u;
  uint32_t characterBase = ((control >> 2u) & 0xFu) * 0x4000u;
  if (!engineB_ && !bitmap) {
    screenBase += ((displayControl >> 27u) & 7u) * 0x10000u;
    characterBase += ((displayControl >> 24u) & 7u) * 0x10000u;
  }

  if (bitmap) {
    // Engine B has a 128 KiB BG address space; unlike engine A it cannot
    // address the 256/512 KiB extended bitmap layouts. Reject pixels beyond
    // the physical engine window instead of aliasing/wrapping them.
    const std::size_t bytesPerPixel = directColor ? 2u : 1u;
    const std::size_t bitmapByte = pixelIndex * bytesPerPixel;
    const std::size_t engineVramSize = engineB_ ? 0x20000u : 0x80000u;
    if (screenBase >= engineVramSize ||
        bitmapByte >= engineVramSize - screenBase) return false;
    if (directColor) {
      const uint16_t pixel = bus.read16(
          NDSBus::Cpu::Arm9, vramBase + screenBase +
                                 static_cast<uint32_t>(pixelIndex * 2u));
      if ((pixel & 0x8000u) == 0u) return false;
      color = expandColor(pixel);
      return true;
    }
    const unsigned paletteIndex = bus.read8(
        NDSBus::Cpu::Arm9,
        vramBase + screenBase + static_cast<uint32_t>(pixelIndex));
    if (paletteIndex == 0u) return false;
    color = paletteColor(bus, (engineB_ ? 0x400u : 0u) +
                                  paletteIndex * 2u);
    return true;
  }

  const unsigned tileX = static_cast<unsigned>(sourceX) >> 3u;
  const unsigned tileY = static_cast<unsigned>(sourceY) >> 3u;
  const uint32_t mapAddress =
      vramBase + screenBase +
      (tileY * (width / 8u) + tileX) * 2u;
  const uint16_t entry = bus.read16(NDSBus::Cpu::Arm9, mapAddress);
  const unsigned tile = entry & 0x03FFu;
  unsigned pixelX = static_cast<unsigned>(sourceX) & 7u;
  unsigned pixelY = static_cast<unsigned>(sourceY) & 7u;
  if ((entry & (1u << 10u)) != 0u) pixelX = 7u - pixelX;
  if ((entry & (1u << 11u)) != 0u) pixelY = 7u - pixelY;
  const unsigned paletteIndex = bus.read8(
      NDSBus::Cpu::Arm9,
      vramBase + characterBase + tile * 64u + pixelY * 8u + pixelX);
  if (paletteIndex == 0u) return false;
  if ((displayControl & (1u << 30u)) != 0u) {
    const std::size_t paletteOffset =
        (((entry >> 12u) & 0xFu) * 512u) + paletteIndex * 2u;
    const uint16_t extended = static_cast<uint16_t>(
        bus.readExtendedPaletteByte(engineB_, false, bg, paletteOffset) |
        (uint16_t{bus.readExtendedPaletteByte(
            engineB_, false, bg, paletteOffset + 1u)} << 8u));
    color = expandColor(extended);
  } else {
    color = paletteColor(bus, (engineB_ ? 0x400u : 0u) +
                                  paletteIndex * 2u);
  }
  return true;
}

bool NDS2DEngine::sampleLargeBitmapBackground(
    const NDSBus& bus, unsigned line, unsigned x, uint32_t& color) const {
  if (engineB_) return false;
  const uint16_t control =
      bus.read16(NDSBus::Cpu::Arm9, 0x0400000Cu);
  const unsigned sizeCode = (control >> 14u) & 3u;
  if (sizeCode > 1u) return false;
  const unsigned width = sizeCode == 0u ? 512u : 1024u;
  const unsigned height = sizeCode == 0u ? 1024u : 512u;
  const uint32_t matrixBase = 0x20u;
  const auto readSigned16 = [&bus](uint32_t offset) {
    return static_cast<int32_t>(static_cast<int16_t>(
        bus.read16(NDSBus::Cpu::Arm9, 0x04000000u + offset)));
  };
  const auto readReference = [&bus](uint32_t offset) {
    uint32_t value =
        bus.read32(NDSBus::Cpu::Arm9, 0x04000000u + offset) & 0x0FFFFFFFu;
    if ((value & 0x08000000u) != 0u) value |= 0xF0000000u;
    return static_cast<int64_t>(static_cast<int32_t>(value));
  };
  const int64_t pa = readSigned16(matrixBase);
  const int64_t pb = readSigned16(matrixBase + 2u);
  const int64_t pc = readSigned16(matrixBase + 4u);
  const int64_t pd = readSigned16(matrixBase + 6u);
  const int64_t referenceX = readReference(matrixBase + 8u);
  const int64_t referenceY = readReference(matrixBase + 12u);
  const int64_t fixedX = referenceX + pb * line + pa * x;
  const int64_t fixedY = referenceY + pd * line + pc * x;
  const auto floorPixel = [](int64_t fixed) {
    return fixed >= 0 ? fixed / 256 : -((-fixed + 255) / 256);
  };
  int64_t sourceX = floorPixel(fixedX);
  int64_t sourceY = floorPixel(fixedY);
  if ((control & (1u << 13u)) != 0u) {
    sourceX = (sourceX % width + width) % width;
    sourceY = (sourceY % height + height) % height;
  } else if (sourceX < 0 || sourceY < 0 ||
             sourceX >= width || sourceY >= height) {
    return false;
  }
  const unsigned paletteIndex = bus.read8(
      NDSBus::Cpu::Arm9,
      NDSBus::kBgVramBase +
          static_cast<uint32_t>(sourceY * width + sourceX));
  if (paletteIndex == 0u) return false;
  color = paletteColor(bus, paletteIndex * 2u);
  return true;
}

bool NDS2DEngine::sampleObject(const NDSBus& bus, unsigned line,
                              unsigned x, unsigned& priority,
                              uint32_t& color, bool& objectWindow,
                              bool& bitmapObject) const {
  const uint32_t ioBase = engineB_ ? 0x04001000u : 0x04000000u;
  const uint32_t displayControl =
      bus.read32(NDSBus::Cpu::Arm9, ioBase);
  objectWindow = false;
  bitmapObject = false;
  if ((displayControl & (1u << 12u)) == 0u) return false;

  constexpr std::array<std::array<std::array<unsigned, 2>, 4>, 3> sizes{{
      {{{8u, 8u}, {16u, 16u}, {32u, 32u}, {64u, 64u}}},
      {{{16u, 8u}, {32u, 8u}, {32u, 16u}, {64u, 32u}}},
      {{{8u, 16u}, {8u, 32u}, {16u, 32u}, {32u, 64u}}}}};
  const std::size_t oamBase = engineB_ ? 0x400u : 0u;
  const unsigned bgMode = displayControl & 7u;
  const uint32_t objModeOffset =
      bgMode >= 3u && bgMode <= 5u ? 0x4000u : 0u;
  const uint32_t objBase =
      (engineB_ ? NDSBus::kObjVramBBase : NDSBus::kObjVramBase) +
      objModeOffset;
  const bool oneDimensional = (displayControl & (1u << 4u)) != 0u;
  const uint16_t mosaic = bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x4Cu);
  const unsigned objectMosaicWidth = ((mosaic >> 8u) & 0xFu) + 1u;
  const unsigned objectMosaicHeight = ((mosaic >> 12u) & 0xFu) + 1u;
  bool found = false;
  unsigned bestPriority = 4u;
  uint32_t bestColor = 0u;

  for (unsigned object = 0; object < 128u; ++object) {
    const std::size_t entry = oamBase + object * 8u;
    const auto readAttr = [&bus, entry](unsigned index) {
      return static_cast<uint16_t>(
          bus.readOamByte(entry + index * 2u) |
          (uint16_t{bus.readOamByte(entry + index * 2u + 1u)} << 8u));
    };
    const uint16_t attr0 = readAttr(0u);
    const uint16_t attr1 = readAttr(1u);
    const uint16_t attr2 = readAttr(2u);
    const bool affine = (attr0 & (1u << 8u)) != 0u;
    if (!affine && (attr0 & (1u << 9u)) != 0u) continue;
    const unsigned objectMode = (attr0 >> 10u) & 0x3u;
    if (objectMode == 2u && (displayControl & (1u << 15u)) == 0u)
      continue; // OBJ window mode is ignored unless OBJ-window is enabled.

    const unsigned shape = (attr0 >> 14u) & 0x3u;
    if (shape >= 3u) continue;
    const unsigned sizeIndex = (attr1 >> 14u) & 0x3u;
    const unsigned width = sizes[shape][sizeIndex][0];
    const unsigned height = sizes[shape][sizeIndex][1];
    const unsigned drawWidth = affine && (attr0 & (1u << 9u)) != 0u
                                   ? width * 2u : width;
    const unsigned drawHeight = affine && (attr0 & (1u << 9u)) != 0u
                                    ? height * 2u : height;
    int objectY = attr0 & 0xFFu;
    int objectX = attr1 & 0x1FFu;
    if (objectY >= 192) objectY -= 256;
    if (objectX >= 256) objectX -= 512;
    const int localY = static_cast<int>(line) - objectY;
    const int localX = static_cast<int>(x) - objectX;
    if (localY < 0 || localY >= static_cast<int>(drawHeight) ||
        localX < 0 || localX >= static_cast<int>(drawWidth))
      continue;
    // OBJ mosaic is enabled independently for each sprite through ATTR0.
    // Quantize its local coordinates before regular flips or affine mapping.
    const bool mosaicEnabled = (attr0 & (1u << 12u)) != 0u;
    const int sampledLocalX = mosaicEnabled
        ? localX - localX % static_cast<int>(objectMosaicWidth) : localX;
    const int sampledLocalY = mosaicEnabled
        ? localY - localY % static_cast<int>(objectMosaicHeight) : localY;
    int sourceX = sampledLocalX;
    int sourceY = sampledLocalY;
    if (affine) {
      const unsigned matrixIndex = (attr1 >> 9u) & 0x1Fu;
      const std::size_t matrixEntry = oamBase + matrixIndex * 32u + 6u;
      const auto matrixValue = [&bus](std::size_t address) {
        return static_cast<int32_t>(static_cast<int16_t>(
            bus.readOamByte(address) |
            (uint16_t{bus.readOamByte(address + 1u)} << 8u)));
      };
      const int pa = matrixValue(matrixEntry);
      const int pb = matrixValue(matrixEntry + 8u);
      const int pc = matrixValue(matrixEntry + 16u);
      const int pd = matrixValue(matrixEntry + 24u);
      const int dx = sampledLocalX - static_cast<int>(drawWidth / 2u);
      const int dy = sampledLocalY - static_cast<int>(drawHeight / 2u);
      sourceX = ((pa * dx + pb * dy) >> 8) +
                static_cast<int>(width / 2u);
      sourceY = ((pc * dx + pd * dy) >> 8) +
                static_cast<int>(height / 2u);
      if (sourceX < 0 || sourceY < 0 || sourceX >= static_cast<int>(width) ||
          sourceY >= static_cast<int>(height)) continue;
    }

    const bool isBitmapObject = objectMode == 3u;
    const bool color256 = (attr0 & (1u << 13u)) != 0u;
    const unsigned tileIndex = attr2 & 0x03FFu;
    const unsigned tileAddressIndex =
        !isBitmapObject && color256 ? (tileIndex & ~1u) : tileIndex;
    const unsigned tileSize = color256 ? 64u : 32u;
    const unsigned pixelX = !affine && (attr1 & (1u << 12u)) != 0u
                                ? width - 1u - static_cast<unsigned>(sourceX)
                                : static_cast<unsigned>(sourceX);
    const unsigned pixelY = !affine && (attr1 & (1u << 13u)) != 0u
                                ? height - 1u - static_cast<unsigned>(sourceY)
                                : static_cast<unsigned>(sourceY);
    uint32_t bitmapColor = 0u;
    unsigned paletteIndex = 0u;
    unsigned bitmapAlpha = 16u;
    if (isBitmapObject) {
      // Bitmap OBJ pixels are RGB555 words. ATTR2 supplies the bitmap's
      // 32-byte-unit base and its 4-bit alpha coefficient.
      const unsigned bitmapMapping = (displayControl >> 5u) & 3u;
      if (bitmapMapping == 3u) continue; // Reserved OBJ bitmap mapping.
      uint32_t bitmapOffset = tileIndex * 32u;
      if (bitmapMapping == 2u) {
        const uint32_t boundary =
            (displayControl & (1u << 22u)) != 0u ? 0x40000u : 0x20000u;
        bitmapOffset = bitmapOffset % boundary +
                       (pixelY * width + pixelX) * 2u;
      } else {
        const unsigned rowStride = bitmapMapping == 0u ? 128u : 256u;
        bitmapOffset += (pixelY * rowStride + pixelX) * 2u;
      }
      const uint16_t pixel = bus.read16(
          NDSBus::Cpu::Arm9, objBase + bitmapOffset);
      if ((pixel & 0x8000u) == 0u) continue;
      bitmapColor = expandColor(pixel);
      bitmapAlpha = (attr2 >> 12u) & 0xFu;
      if (bitmapAlpha == 0u) continue;
      bitmapAlpha = std::min(bitmapAlpha, 16u);
    } else {
      const unsigned tileX = pixelX / 8u;
      const unsigned tileY = pixelY / 8u;
      const unsigned inTileX = pixelX & 7u;
      const unsigned inTileY = pixelY & 7u;
      const unsigned mappingBoundary =
          32u << ((displayControl >> 20u) & 3u);
      const uint32_t base = tileAddressIndex *
          (oneDimensional ? mappingBoundary : 32u);
      uint32_t tileOffset = 0u;
      if (oneDimensional) {
        const unsigned tilesPerRow = width / 8u;
        tileOffset = (tileY * tilesPerRow + tileX) * tileSize;
      } else {
        tileOffset = (tileY * 32u + tileX) * tileSize;
      }
      const uint32_t pixelOffset =
          base + tileOffset + inTileY * (color256 ? 8u : 4u) +
          (color256 ? inTileX : inTileX / 2u);
      const uint8_t packed =
          bus.read8(NDSBus::Cpu::Arm9, objBase + pixelOffset);
      paletteIndex = color256
          ? packed
          : ((inTileX & 1u) != 0u ? packed >> 4u : packed & 0xFu);
      if (paletteIndex == 0u) continue;
    }
    if (objectMode == 2u) {
      objectWindow = true;
      continue;
    }

    const unsigned objectPriority = (attr2 >> 10u) & 0x3u;
    if (objectPriority >= bestPriority) continue;
    if (isBitmapObject) {
      bestColor = (bitmapColor & 0x00FFFFFFu) |
                  ((bitmapAlpha * 255u / 16u) << 24u);
    } else if (color256 && (displayControl & (1u << 31u)) != 0u) {
      // OBJ extended palettes are addressed as 16 consecutive 512-byte
      // banks selected by ATTR2.Palette; only nonzero indices are opaque.
      const std::size_t offset =
          (((attr2 >> 12u) & 0xFu) * 512u) + paletteIndex * 2u;
      const uint16_t extended = static_cast<uint16_t>(
          bus.readExtendedPaletteByte(engineB_, true, 0u, offset) |
          (uint16_t{bus.readExtendedPaletteByte(engineB_, true, 0u,
                                                 offset + 1u)} << 8u));
      bestColor = expandColor(extended);
    } else {
      const std::size_t paletteOffset =
          (engineB_ ? 0x600u : 0x200u) +
          (color256 ? paletteIndex * 2u
                    : (((attr2 >> 12u) & 0xFu) * 32u + paletteIndex * 2u));
      bestColor = paletteColor(bus, paletteOffset);
    }
    if (objectMode == 1u) bestColor = (bestColor & 0x00FFFFFFu) | 0x80000000u;
    bestPriority = objectPriority;
    bitmapObject = isBitmapObject;
    found = true;
  }
  if (found) {
    priority = bestPriority;
    color = bestColor;
  }
  return found;
}

namespace {
bool inWindow(unsigned coordinate, unsigned start, unsigned end) {
  return start <= end ? coordinate >= start && coordinate < end
                      : coordinate >= start || coordinate < end;
}
uint32_t alphaBlend(uint32_t source, uint32_t target, unsigned eva,
                    unsigned evb) {
  uint32_t result = 0xFF000000u;
  for (unsigned shift : {0u, 8u, 16u}) {
    const unsigned a = (source >> shift) & 0xFFu;
    const unsigned b = (target >> shift) & 0xFFu;
    const unsigned value = std::min(255u, (a * eva + b * evb) / 16u);
    result |= value << shift;
  }
  return result;
}
uint32_t adjustBrightness(uint32_t color, unsigned factor,
                          bool brighten) {
  uint32_t result = 0xFF000000u;
  factor = std::min(factor, 16u);
  for (unsigned shift : {0u, 8u, 16u}) {
    const unsigned component = (color >> shift) & 0xFFu;
    const unsigned adjusted = brighten
        ? component + ((255u - component) * factor) / 16u
        : component - (component * factor) / 16u;
    result |= adjusted << shift;
  }
  return result;
}
}  // namespace

void NDS2DEngine::renderScanline(
    const NDSBus& bus, unsigned line, Scanline& output,
    const NDS3DEngine::Scanline* threeDLine) const {
  const uint32_t ioBase = engineB_ ? 0x04001000u : 0x04000000u;
  const uint32_t displayControl =
      bus.read32(NDSBus::Cpu::Arm9, ioBase);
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
  const unsigned bgMode = displayControl & 0x7u;
  if (bgMode > 6u || (engineB_ && bgMode == 6u)) return;

  struct Layer {
    unsigned index;
    unsigned priority;
  };
  std::array<Layer, 4> layers{};
  unsigned layerCount = 0u;
  for (unsigned bg = 0; bg < 4u; ++bg) {
    if (bgMode == 6u && (engineB_ || bg == 1u || bg == 3u)) continue;
    if ((displayControl & (1u << (8u + bg))) == 0u) continue;
    // Modes 3-5 retain BG0/BG1 text layers and expose BG3 as an
    // extended rotoscale layer. Mode 6 is BG0 3D plus BG2 large bitmap.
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

  const uint16_t win0h = bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x40u);
  const uint16_t win1h = bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x42u);
  const uint16_t win0v = bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x44u);
  const uint16_t win1v = bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x46u);
  const uint16_t winin = bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x48u);
  const uint16_t winout = bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x4Au);
  const bool win0Enabled = (displayControl & (1u << 13u)) != 0u;
  const bool win1Enabled = (displayControl & (1u << 14u)) != 0u;
  const uint16_t blendControl = bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x50u);
  const uint16_t blendAlpha = bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x52u);
  const unsigned eva = std::min(16u, blendAlpha & 31u);
  const unsigned evb = std::min(16u, (blendAlpha >> 8u) & 31u);
  const uint16_t mosaic = bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x4Cu);
  const unsigned bgMosaicWidth = (mosaic & 0xFu) + 1u;
  const unsigned bgMosaicHeight = ((mosaic >> 4u) & 0xFu) + 1u;
  const bool threeDLayerActive =
      !engineB_ && (((displayControl & (1u << 3u)) != 0u) || bgMode == 6u);
  for (unsigned x = 0; x < kScreenWidth; ++x) {
    unsigned objectPriority = 4u;
    uint32_t objectColor = 0u;
    bool objectWindow = false;
    bool objectBitmap = false;
    const bool objectVisible = sampleObject(
        bus, line, x, objectPriority, objectColor, objectWindow, objectBitmap);
    // With both hardware windows disabled, WINOUT must not suppress
    // layers: the window mask is inactive and every layer is visible.
    unsigned windowMask = (win0Enabled || win1Enabled)
                              ? (winout & 0x3Fu) : 0x3Fu;
    if (win0Enabled &&
        inWindow(x, win0h >> 8u, win0h & 0xFFu) &&
        inWindow(line, win0v >> 8u, win0v & 0xFFu)) {
      windowMask = winin & 0x3Fu;
    } else if (win1Enabled &&
               inWindow(x, win1h >> 8u, win1h & 0xFFu) &&
               inWindow(line, win1v >> 8u, win1v & 0xFFu)) {
      windowMask = (winin >> 8u) & 0x3Fu;
    } else if (objectWindow) {
      windowMask = (winout >> 8u) & 0x3Fu;
    }
    uint32_t backgroundColor = backdrop;
    unsigned backgroundPriority = 4u;
    unsigned backgroundLayer = 5u; // Backdrop is BLDCNT target bit 5.
    uint32_t secondBackgroundColor = backdrop;
    unsigned secondBackgroundPriority = 4u;
    unsigned secondBackgroundLayer = 5u;
    bool haveBackground = false;
    bool haveSecondBackground = false;
    for (unsigned layer = 0; layer < layerCount; ++layer) {
      uint32_t color = backdrop;
      const unsigned bg = layers[layer].index;
      if ((windowMask & (1u << bg)) == 0u) continue;
      const uint16_t bgControl = bus.read16(
          NDSBus::Cpu::Arm9, ioBase + 0x08u + bg * 2u);
      const bool bg0ThreeD = bg == 0u && threeDLayerActive;
      // The 3D layer does not support BG mosaic or vertical scrolling.
      const bool mosaicEnabled =
          (bgControl & (1u << 6u)) != 0u && !bg0ThreeD;
      const unsigned sampleX =
          mosaicEnabled ? x - (x % bgMosaicWidth) : x;
      const unsigned sampleLine =
          mosaicEnabled ? line - (line % bgMosaicHeight) : line;
      bool visible = false;
      if (bg == 0u && !engineB_ &&
          ((displayControl & (1u << 3u)) != 0u || bgMode == 6u)) {
        if (threeDLine != nullptr) {
          const unsigned scrollX =
              bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x10u) & 0x01FFu;
          const unsigned sourceX = (x + scrollX) & 0x01FFu;
          if (sourceX < kScreenWidth) {
            color = (*threeDLine)[sourceX];
            visible = (color >> 24u) != 0u;
          }
        }
      } else if (bgMode == 6u && bg == 2u) {
        visible = sampleLargeBitmapBackground(
            bus, sampleLine, sampleX, color);
      } else {
        const bool extendedAffine =
            (bgMode >= 3u && bgMode <= 5u && bg == 3u) ||
            (bgMode == 5u && bg == 2u);
        const bool modeFourAffine = bgMode == 4u && bg == 2u;
        const bool regularAffine =
            (bgMode == 1u && bg == 3u) || (bgMode == 2u && bg >= 2u);
        if (extendedAffine) {
          visible = sampleExtendedAffineBackground(
              bus, bg, sampleLine, sampleX, color);
        } else if (modeFourAffine || regularAffine) {
          visible = sampleAffineBackground(bus, bg, sampleLine, sampleX,
                                            color);
        } else {
          visible = sampleTextBackground(bus, bg, sampleLine, sampleX, color);
        }
      }
      if (!visible) continue;
      if (!haveBackground) {
        backgroundColor = color;
        backgroundPriority = layers[layer].priority;
        backgroundLayer = bg;
        haveBackground = true;
      } else if (!haveSecondBackground) {
        secondBackgroundColor = color;
        secondBackgroundPriority = layers[layer].priority;
        secondBackgroundLayer = bg;
        haveSecondBackground = true;
        break;
      }
    }

    // Resolve the two foremost visible layers before applying effects. OBJ
    // priority is interleaved with BG priority; the backdrop is always last.
    // At equal BG priority, an OBJ is in front of the BG. BG/BG ties are
    // resolved by BG number earlier when the layer list is sorted.
    const bool objectWins = (windowMask & (1u << 4u)) != 0u &&
                            objectVisible &&
                            objectPriority <= backgroundPriority;
    const bool semiTransparent = objectWins && (objectColor >> 24u) < 0xFFu;
    const unsigned effect = (blendControl >> 6u) & 3u;
    uint32_t firstColor = objectWins ? objectColor : backgroundColor;
    unsigned firstTarget = objectWins ? 4u : backgroundLayer;
    uint32_t secondColor = backdrop;
    unsigned secondTarget = 5u;
    if (objectWins) {
      secondColor = backgroundColor;
      secondTarget = backgroundLayer;
    } else if (objectVisible && objectPriority > backgroundPriority &&
               (!haveSecondBackground ||
                objectPriority <= secondBackgroundPriority)) {
      secondColor = objectColor;
      secondTarget = 4u;
    } else if (haveSecondBackground) {
      secondColor = secondBackgroundColor;
      secondTarget = secondBackgroundLayer;
    }

    // BLDCNT's second-target mask occupies bits 8-13; first-target
    // bits 0-5 use the same layer indices without this offset.
    const bool secondTargetEnabled =
        (blendControl & (1u << (8u + secondTarget))) != 0u;
    const bool firstTargetEnabled = firstTarget < 6u &&
        (blendControl & (1u << firstTarget)) != 0u;
    const bool effectsEnabled = (windowMask & (1u << 5u)) != 0u;
    uint32_t composed = firstColor;
    const bool forcedObjAlpha = objectWins && semiTransparent;
    const bool forced3DAlpha =
        !objectWins && backgroundLayer == 0u && threeDLayerActive &&
        ((backgroundColor >> 24u) & 0xFFu) < 0xFFu;
    if (secondTargetEnabled &&
        (forcedObjAlpha || forced3DAlpha ||
         (effectsEnabled && firstTargetEnabled && effect == 1u))) {
      unsigned objectEva = eva;
      unsigned objectEvb = evb;
      if (objectWins && objectBitmap) {
        objectEva = std::min(
            16u, (((objectColor >> 24u) & 0xFFu) * 16u + 127u) / 255u);
        objectEvb = 16u - objectEva;
      } else if (forced3DAlpha) {
        objectEva = std::min(
            16u, (((backgroundColor >> 24u) & 0xFFu) * 16u + 127u) /
                     255u);
        objectEvb = 16u - objectEva;
      }
      composed = alphaBlend(firstColor, secondColor, objectEva, objectEvb);
    } else if (objectWins) {
      // Sprite alpha is not a general framebuffer alpha channel. If the
      // second target is unavailable, the sprite is displayed opaque.
      composed = (objectColor & 0x00FFFFFFu) | 0xFF000000u;
    }

    // Brightness operates on the resolved top layer only. Alpha blending
    // takes precedence, as on hardware.
    if (!forcedObjAlpha && !forced3DAlpha && effectsEnabled &&
        firstTargetEnabled && (effect == 2u || effect == 3u)) {
      const unsigned factor =
          std::min(16u, bus.read16(NDSBus::Cpu::Arm9, ioBase + 0x54u) & 31u);
      composed = adjustBrightness(composed, factor, effect == 2u);
    }
    output[x] = composed;
  }
}

#include "emulators/ppu/gba_ppu/GBAPPU.hh"

#include <algorithm>
#include <cmath>
namespace {
constexpr uint16_t kDispCnt = 0;
uint16_t io16(GBABus& b, uint16_t o) { return b.io16(o); }
}  // namespace

uint8_t GBAPPU::expand5(uint16_t value) {
  const uint8_t v = static_cast<uint8_t>(value & 31u);
  return static_cast<uint8_t>((v << 3u) | (v >> 2u));
}

uint16_t GBAPPU::applyColorEffects(uint16_t color, unsigned layer,
                                   std::size_t pixel,
                                   bool semiTransparent) const {
  if (pixel >= pixelColor_.size()) return color;
  const auto& io = bus_.io();
  const auto readIo16 = [&io](std::size_t offset) {
    return static_cast<uint16_t>(
        io[offset] | (static_cast<uint16_t>(io[offset + 1u]) << 8u));
  };
  const uint16_t control = readIo16(0x0050);
  const unsigned effect = (control >> 6u) & 3u;
  const uint16_t firstTargets = static_cast<uint16_t>(control & 0x003Fu);
  const uint16_t secondTargets =
      static_cast<uint16_t>((control >> 8u) & 0x003Fu);
  const unsigned layerBit = layer < 6u ? layer : 5u;
  const unsigned backdropLayer =
      pixelLayer_[pixel] < 6u ? pixelLayer_[pixel] : 5u;
  const bool firstTarget = (firstTargets & (1u << layerBit)) != 0;
  const bool secondTarget = (secondTargets & (1u << backdropLayer)) != 0;

  // Semi-transparent OBJ pixels force alpha blending when the underlying
  // pixel is selected as a second target. Otherwise they are drawn normally.
  if (semiTransparent && !secondTarget) return color;
  // Bit 5 of the window mask disables colour effects for this pixel, which
  // games use to highlight one menu entry. Semi-transparent OBJ still blend.
  const bool effectsEnabled = (pixelWindow_[pixel] & 0x20u) != 0;
  if (!semiTransparent && !effectsEnabled) return color;
  const bool blend =
      secondTarget && (semiTransparent || (effect == 1u && firstTarget));
  if (blend) {
    const uint16_t alpha = readIo16(0x0052);
    const unsigned eva = std::min<unsigned>(alpha & 31u, 16u);
    const unsigned evb = std::min<unsigned>((alpha >> 8u) & 31u, 16u);
    const uint16_t backdrop = pixelColor_[pixel];
    uint16_t result = 0;
    for (unsigned shift : {0u, 5u, 10u}) {
      const unsigned a = (color >> shift) & 31u;
      const unsigned b = (backdrop >> shift) & 31u;
      const unsigned mixed = std::min<unsigned>(31u, (a * eva + b * evb) / 16u);
      result |= static_cast<uint16_t>(mixed << shift);
    }
    return result;
  }
  if (!firstTarget || (effect != 2u && effect != 3u)) return color;
  const unsigned amount = std::min<unsigned>(readIo16(0x0054) & 31u, 16u);
  uint16_t result = 0;
  for (unsigned shift : {0u, 5u, 10u}) {
    const unsigned component = (color >> shift) & 31u;
    const unsigned adjusted =
        effect == 2u ? component + ((31u - component) * amount) / 16u
                     : component - (component * amount) / 16u;
    result |= static_cast<uint16_t>(adjusted << shift);
  }
  return result;
}

void GBAPPU::renderBitmapMode(unsigned mode, unsigned line, unsigned xStart,
                              unsigned xEnd) {
  const uint16_t control = io16(bus_, kDispCnt);
  const unsigned page = (control & 0x10u) ? 0xA000u : 0u;
  const unsigned priority = io16(bus_, 0x000Cu) & 3u;
  const auto& vram = bus_.vram();
  const auto& palette = bus_.paletteRam();
  for (unsigned y = line; y < line + 1u; ++y)
    for (unsigned x = xStart; x < xEnd; ++x) {
      const std::size_t pixel = static_cast<std::size_t>(y) * kWidth + x;
      // Bitmap modes use BG2. A disabled BG2 or a window that masks BG2
      // leaves the backdrop/underlying layers visible at this pixel.
      if ((control & 0x0400u) == 0 || (pixelWindow_[pixel] & 0x04u) == 0)
        continue;
      uint16_t color = 0;
      bool present = true;
      if (mode == 3) {
        const std::size_t p = pixel * 2u;
        color = static_cast<uint16_t>(vram[p] | (uint16_t{vram[p + 1u]} << 8u));
      } else if (mode == 4) {
        const std::size_t p = page + pixel;
        const uint8_t index = vram[p];
        color = static_cast<uint16_t>(
            palette[index * 2u] | (uint16_t{palette[index * 2u + 1u]} << 8u));
      } else if (x < 160u && y < 128u) {
        const std::size_t p =
            page + (static_cast<std::size_t>(y) * 160u + x) * 2u;
        color = static_cast<uint16_t>(vram[p] | (uint16_t{vram[p + 1u]} << 8u));
      } else {
        present = false;
      }
      if (!present) continue;
      color = applyColorEffects(color, 2u, pixel);
      pixelColor_[pixel] = color;
      pixelLayer_[pixel] = 2u;
      pixelPriority_[pixel] = static_cast<uint8_t>(priority);
      const std::size_t out = pixel * 4u;
      framebuffer_[out] = expand5(color);
      framebuffer_[out + 1u] = expand5(color >> 5u);
      framebuffer_[out + 2u] = expand5(color >> 10u);
      framebuffer_[out + 3u] = 0xFF;
    }
}

void GBAPPU::buildWindowMask(unsigned line, unsigned xStart, unsigned xEnd) {
  const uint16_t display = io16(bus_, kDispCnt);
  const uint16_t win0h = io16(bus_, 0x0040u), win1h = io16(bus_, 0x0042u);
  const uint16_t win0v = io16(bus_, 0x0044u), win1v = io16(bus_, 0x0046u);
  const uint16_t winIn = io16(bus_, 0x0048u), winOut = io16(bus_, 0x004Au);
  const auto inside = [](unsigned value, unsigned start, unsigned finish) {
    return start <= finish ? (value >= start && value < finish)
                           : (value >= start || value < finish);
  };
  const bool win0 = (display & 0x2000u) != 0, win1 = (display & 0x4000u) != 0;
  for (unsigned y = line; y == line; ++y)
    for (unsigned x = xStart; x < xEnd; ++x) {
      uint8_t mask = 0x3Fu;
      if (win0 && inside(x, win0h >> 8u, win0h & 0xFFu) &&
          inside(y, win0v >> 8u, win0v & 0xFFu))
        mask = static_cast<uint8_t>(winIn & 0x3Fu);
      else if (win1 && inside(x, win1h >> 8u, win1h & 0xFFu) &&
               inside(y, win1v >> 8u, win1v & 0xFFu))
        mask = static_cast<uint8_t>((winIn >> 8u) & 0x3Fu);
      else if (display & 0xE000u)
        mask = static_cast<uint8_t>(winOut & 0x3Fu);
      pixelWindow_[static_cast<std::size_t>(y) * kWidth + x] = mask;
    }
  // OBJ-window pixels replace the outside mask, but never override WIN0/WIN1.
  if ((display & 0x9000u) != 0x9000u) return;
  const auto& oam = bus_.oam();
  const auto& vram = bus_.vram();
  constexpr unsigned dims[3][4][2] = {{{8, 8}, {16, 16}, {32, 32}, {64, 64}},
                                      {{16, 8}, {32, 8}, {32, 16}, {64, 32}},
                                      {{8, 16}, {8, 32}, {16, 32}, {32, 64}}};
  const uint8_t objMask = static_cast<uint8_t>((winOut >> 8u) & 0x3Fu);
  const bool oneDimensional = (display & 0x40u) != 0;
  const auto readOam16 = [&oam](std::size_t offset) {
    return static_cast<int16_t>(oam[offset] |
                                (uint16_t{oam[offset + 1u]} << 8u));
  };
  for (unsigned object = 0; object < 128; ++object) {
    const std::size_t base = static_cast<std::size_t>(object) * 8u;
    const uint16_t a0 =
        static_cast<uint16_t>(oam[base] | (uint16_t{oam[base + 1u]} << 8u));
    const uint16_t a1 = static_cast<uint16_t>(oam[base + 2u] |
                                              (uint16_t{oam[base + 3u]} << 8u));
    const uint16_t a2 = static_cast<uint16_t>(oam[base + 4u] |
                                              (uint16_t{oam[base + 5u]} << 8u));
    if (((a0 >> 10u) & 3u) != 2u || (a0 >> 14u) == 3u) continue;
    const bool affine = (a0 & 0x0100u) != 0;
    if (!affine && (a0 & 0x0200u) != 0) continue;
    const unsigned shape = a0 >> 14u, size = (a1 >> 14u) & 3u;
    const unsigned width = dims[shape][size][0], height = dims[shape][size][1];
    const bool doubleSize = affine && (a0 & 0x0200u) != 0;
    const unsigned drawWidth = doubleSize ? width * 2u : width;
    const unsigned drawHeight = doubleSize ? height * 2u : height;
    int originX = a1 & 0x01FFu, originY = a0 & 0x00FFu;
    if (originX >= 256) originX -= 512;
    if (originY >= 160) originY -= 256;
    const bool color256 = (a0 & 0x2000u) != 0;
    const unsigned tileBase =
        color256 ? ((a2 & 0x03FFu) & ~1u) : (a2 & 0x03FFu);
    const unsigned paletteBank = (a2 >> 12u) & 15u;
    const bool hflip = !affine && (a1 & 0x1000u) != 0;
    const bool vflip = !affine && (a1 & 0x2000u) != 0;
    const unsigned matrixIndex = (a1 >> 9u) & 31u;
    const std::size_t matrixBase = static_cast<std::size_t>(matrixIndex) * 32u;
    const int pa = affine ? readOam16(matrixBase + 6u) : 0x100;
    const int pb = affine ? readOam16(matrixBase + 14u) : 0;
    const int pc = affine ? readOam16(matrixBase + 22u) : 0;
    const int pd = affine ? readOam16(matrixBase + 30u) : 0x100;
    // Only the sprite row that falls on this line, if any.
    const int row = static_cast<int>(line) - originY;
    const bool onLine = row >= 0 && row < static_cast<int>(drawHeight);
    for (unsigned dy = onLine ? static_cast<unsigned>(row) : drawHeight;
         dy < drawHeight; dy += drawHeight) {
      const int y = static_cast<int>(line);
      for (unsigned dx = 0; dx < drawWidth; ++dx) {
        const int x = originX + static_cast<int>(dx);
        if (x < static_cast<int>(xStart) || x >= static_cast<int>(xEnd))
          continue;
        int sourceX = 0, sourceY = 0;
        if (affine) {
          sourceX =
              ((pa * (static_cast<int>(dx) - static_cast<int>(drawWidth / 2u)) +
                pb * (static_cast<int>(dy) -
                      static_cast<int>(drawHeight / 2u))) >>
               8) +
              static_cast<int>(width / 2u);
          sourceY =
              ((pc * (static_cast<int>(dx) - static_cast<int>(drawWidth / 2u)) +
                pd * (static_cast<int>(dy) -
                      static_cast<int>(drawHeight / 2u))) >>
               8) +
              static_cast<int>(height / 2u);
          if (sourceX < 0 || sourceY < 0 ||
              sourceX >= static_cast<int>(width) ||
              sourceY >= static_cast<int>(height))
            continue;
        } else {
          sourceX =
              hflip ? static_cast<int>(width - 1u - dx) : static_cast<int>(dx);
          sourceY =
              vflip ? static_cast<int>(height - 1u - dy) : static_cast<int>(dy);
        }
        const unsigned sx = static_cast<unsigned>(sourceX);
        const unsigned sy = static_cast<unsigned>(sourceY);
        const unsigned tilesPerRow = oneDimensional ? width / 8u : 32u;
        const unsigned tile = tileBase + (sy / 8u) * tilesPerRow +
                              (sx / 8u) * (color256 ? 2u : 1u);
        const std::size_t tileOffset =
            0x10000u + (static_cast<std::size_t>(tile) * 32u % 0x8000u);
        uint8_t index = 0;
        if (color256) {
          index = vram[(tileOffset + (sy & 7u) * 8u + (sx & 7u)) % vram.size()];
        } else {
          const uint8_t packed =
              vram[(tileOffset + (sy & 7u) * 4u + (sx & 7u) / 2u) %
                   vram.size()];
          index =
              static_cast<uint8_t>(((sx & 1u) ? packed >> 4u : packed) & 15u);
          if (index) index = static_cast<uint8_t>(index + paletteBank * 16u);
        }
        if (index == 0) continue;
        const unsigned ux = static_cast<unsigned>(x),
                       uy = static_cast<unsigned>(y);
        const bool covered0 = win0 && inside(ux, win0h >> 8u, win0h & 0xFFu) &&
                              inside(uy, win0v >> 8u, win0v & 0xFFu);
        const bool covered1 = win1 && inside(ux, win1h >> 8u, win1h & 0xFFu) &&
                              inside(uy, win1v >> 8u, win1v & 0xFFu);
        if (!covered0 && !covered1)
          pixelWindow_[static_cast<std::size_t>(y) * kWidth + ux] = objMask;
      }
    }
  }
}

void GBAPPU::renderBackgrounds(unsigned mode, unsigned line, unsigned xStart,
                               unsigned xEnd) {
  const uint16_t display = io16(bus_, kDispCnt);
  const auto& vram = bus_.vram();
  const auto& palette = bus_.paletteRam();
  // Draw lowest-priority backgrounds first. At equal priority, BG0 is in
  // front of BG1, BG2 and BG3, so descending layer order is intentional.
  for (int priority = 3; priority >= 0; --priority) {
    for (int layer = 3; layer >= 0; --layer) {
      if ((display & (1u << (8u + static_cast<unsigned>(layer)))) == 0)
        continue;
      if ((mode == 1 && layer == 3) || (mode == 2 && layer < 2)) continue;
      const bool affine =
          (mode == 1 && layer == 2) || (mode == 2 && layer >= 2);
      const uint16_t control =
          io16(bus_, static_cast<uint16_t>(0x0008u + layer * 2u));
      if ((control & 3u) != static_cast<unsigned>(priority)) continue;
      const unsigned charBase = ((control >> 2u) & 3u) * 0x4000u;
      const unsigned screenBase = ((control >> 8u) & 31u) * 0x800u;
      const bool color256 = (control & 0x80u) != 0;
      const unsigned size = (control >> 14u) & 3u;
      const unsigned width =
          affine ? (128u << size) : (256u << ((size & 1u) ? 1u : 0u));
      const unsigned height =
          affine ? (128u << size) : (256u << ((size & 2u) ? 1u : 0u));
      const bool mosaic = (control & 0x40u) != 0;
      const unsigned mosaicX = mosaic ? ((io16(bus_, 0x004Cu) & 15u) + 1u) : 1u;
      const unsigned mosaicY =
          mosaic ? (((io16(bus_, 0x004Cu) >> 4u) & 15u) + 1u) : 1u;
      int pa = 0x100, pb = 0, pc = 0, pd = 0x100;
      int refX = 0, refY = 0;
      if (affine) {
        const uint16_t matrixBase =
            static_cast<uint16_t>(0x0020u + (layer - 2u) * 0x10u);
        pa = static_cast<int16_t>(io16(bus_, matrixBase));
        pb = static_cast<int16_t>(io16(bus_, matrixBase + 2u));
        pc = static_cast<int16_t>(io16(bus_, matrixBase + 4u));
        pd = static_cast<int16_t>(io16(bus_, matrixBase + 6u));
        const auto signed28 = [this](uint16_t offset) {
          uint32_t value = bus_.io32(offset) & 0x0FFFFFFFu;
          if (value & 0x08000000u) value |= 0xF0000000u;
          return static_cast<int32_t>(value);
        };
        refX = signed28(static_cast<uint16_t>(matrixBase + 8u));
        refY = signed28(static_cast<uint16_t>(matrixBase + 12u));
      }
      const unsigned scrollX =
          affine ? 0u
                 : io16(bus_, static_cast<uint16_t>(0x0010u + layer * 4u)) &
                       0x1FFu;
      const unsigned scrollY =
          affine ? 0u
                 : io16(bus_, static_cast<uint16_t>(0x0012u + layer * 4u)) &
                       0x1FFu;
      const bool wrap = (control & 0x2000u) != 0;
      for (unsigned y = line; y < line + 1u; ++y)
        for (unsigned x = xStart; x < xEnd; ++x) {
          unsigned sx = 0, sy = 0;
          if (affine) {
            const unsigned sampleX = mosaic ? (x / mosaicX) * mosaicX : x;
            const unsigned sampleY = mosaic ? (y / mosaicY) * mosaicY : y;
            const int mx = (refX + pa * static_cast<int>(sampleX) +
                            pb * static_cast<int>(sampleY)) >>
                           8;
            const int my = (refY + pc * static_cast<int>(sampleX) +
                            pd * static_cast<int>(sampleY)) >>
                           8;
            if (!wrap && (mx < 0 || my < 0 || mx >= static_cast<int>(width) ||
                          my >= static_cast<int>(height)))
              continue;
            sx = static_cast<unsigned>(
                (mx % static_cast<int>(width) + static_cast<int>(width)) %
                static_cast<int>(width));
            sy = static_cast<unsigned>(
                (my % static_cast<int>(height) + static_cast<int>(height)) %
                static_cast<int>(height));
          } else {
            sx = (x + scrollX) % width;
            sy = (y + scrollY) % height;
            if (mosaic) {
              sx = (sx / mosaicX) * mosaicX;
              sy = (sy / mosaicY) * mosaicY;
            }
          }
          uint8_t index = 0;
          if (affine) {
            const unsigned tileX = sx / 8u, tileY = sy / 8u;
            const unsigned tilesPerRow = width / 8u;
            const std::size_t map = screenBase + tileY * tilesPerRow + tileX;
            const unsigned tile = vram[map % vram.size()];
            const std::size_t tileOffset =
                charBase + tile * 64u + (sy & 7u) * 8u + (sx & 7u);
            index = vram[tileOffset % vram.size()];
          } else {
            const unsigned tx = sx / 8u, ty = sy / 8u;
            const unsigned blockX = tx / 32u, blockY = ty / 32u;
            const unsigned block =
                (width == 512u ? blockX : 0u) +
                (height == 512u ? blockY * (width / 256u) : 0u);
            const std::size_t map = screenBase + block * 0x800u +
                                    ((ty % 32u) * 32u + (tx % 32u)) * 2u;
            const uint16_t entry = static_cast<uint16_t>(
                vram[map % vram.size()] |
                (uint16_t{vram[(map + 1u) % vram.size()]} << 8u));
            unsigned px = sx & 7u, py = sy & 7u;
            if (entry & 0x400u) px = 7u - px;
            if (entry & 0x800u) py = 7u - py;
            const unsigned tile = entry & 0x3FFu;
            const std::size_t tileOffset = charBase + tile * 32u;
            if (color256)
              index = vram[(tileOffset + py * 8u + px) % vram.size()];
            else {
              const uint8_t packed =
                  vram[(tileOffset + py * 4u + px / 2u) % vram.size()];
              index =
                  static_cast<uint8_t>((px & 1u) ? packed >> 4u : packed & 15u);
              if (index)
                index =
                    static_cast<uint8_t>(index + ((entry >> 12u) & 15u) * 16u);
            }
          }
          if (index == 0) continue;
          const std::size_t paletteOffset =
              static_cast<std::size_t>(index) * 2u;
          uint16_t color = static_cast<uint16_t>(
              palette[paletteOffset] |
              (uint16_t{palette[paletteOffset + 1u]} << 8u));
          const std::size_t pixel = static_cast<std::size_t>(y) * kWidth + x;
          if ((pixelWindow_[pixel] & (1u << static_cast<unsigned>(layer))) == 0)
            continue;
          color = applyColorEffects(color, static_cast<unsigned>(layer), pixel);
          pixelColor_[pixel] = color;
          pixelLayer_[pixel] = static_cast<uint8_t>(layer);
          const std::size_t out = pixel * 4u;
          framebuffer_[out] = expand5(color);
          framebuffer_[out + 1] = expand5(color >> 5u);
          framebuffer_[out + 2] = expand5(color >> 10u);
          pixelPriority_[pixel] = static_cast<uint8_t>(priority);
        }
    }
  }
}

void GBAPPU::renderSprites(unsigned line, unsigned xStart, unsigned xEnd) {
  if ((io16(bus_, kDispCnt) & 0x1000u) == 0) return;
  const auto& vram = bus_.vram();
  const auto& palette = bus_.paletteRam();
  const auto& oam = bus_.oam();
  const bool oneDimensional = (io16(bus_, kDispCnt) & 0x40u) != 0;
  constexpr unsigned dimensions[3][4][2] = {
      {{8, 8}, {16, 16}, {32, 32}, {64, 64}},
      {{16, 8}, {32, 8}, {32, 16}, {64, 32}},
      {{8, 16}, {8, 32}, {16, 32}, {32, 64}}};
  // Lower numeric OBJ priority wins; reverse OAM order keeps lower indices
  // in front when priorities are equal.
  for (int priority = 3; priority >= 0; --priority) {
    for (int object = 127; object >= 0; --object) {
      const std::size_t base = static_cast<std::size_t>(object) * 8u;
      const uint16_t a0 =
          static_cast<uint16_t>(oam[base] | (uint16_t{oam[base + 1]} << 8u));
      const uint16_t a1 = static_cast<uint16_t>(
          oam[base + 2] | (uint16_t{oam[base + 3]} << 8u));
      const uint16_t a2 = static_cast<uint16_t>(
          oam[base + 4] | (uint16_t{oam[base + 5]} << 8u));
      const unsigned shape = a0 >> 14u, size = (a1 >> 14u) & 3u;
      const bool affine = (a0 & 0x0100u) != 0;
      const unsigned objectMode = (a0 >> 10u) & 3u;
      if (shape == 3u || objectMode >= 2u || (!affine && (a0 & 0x0200u) != 0u))
        continue;
      const unsigned width = dimensions[shape][size][0],
                     height = dimensions[shape][size][1];
      const bool doubleSize = affine && (a0 & 0x0200u) != 0u;
      const unsigned drawWidth = doubleSize ? width * 2u : width;
      const unsigned drawHeight = doubleSize ? height * 2u : height;
      if (((a2 >> 10u) & 3u) != static_cast<unsigned>(priority)) continue;
      const bool color256 = (a0 & 0x2000u) != 0;
      const bool mosaic = (a0 & 0x1000u) != 0;
      const uint16_t mosaicControl = io16(bus_, 0x004Cu);
      const unsigned mosaicX =
          mosaic ? (((mosaicControl >> 8u) & 15u) + 1u) : 1u;
      const unsigned mosaicY =
          mosaic ? (((mosaicControl >> 12u) & 15u) + 1u) : 1u;
      const unsigned tileBase =
          color256 ? ((a2 & 0x03FFu) & ~1u) : (a2 & 0x03FFu);
      const unsigned paletteBank = (a2 >> 12u) & 15u;
      int originX = a1 & 0x01FFu, originY = a0 & 0x00FFu;
      if (originX >= 256) originX -= 512;
      if (originY >= 160) originY -= 256;
      const bool hflip = !affine && (a1 & 0x1000u) != 0;
      const bool vflip = !affine && (a1 & 0x2000u) != 0;
      const unsigned matrixIndex = (a1 >> 9u) & 31u;
      const std::size_t matrixBase =
          static_cast<std::size_t>(matrixIndex) * 32u;
      const auto readOam16 = [&oam](std::size_t offset) {
        return static_cast<int16_t>(oam[offset] |
                                    (uint16_t{oam[offset + 1u]} << 8u));
      };
      const int pa = affine ? readOam16(matrixBase + 6u) : 0x100;
      const int pb = affine ? readOam16(matrixBase + 14u) : 0;
      const int pc = affine ? readOam16(matrixBase + 22u) : 0;
      const int pd = affine ? readOam16(matrixBase + 30u) : 0x100;
      // Only the sprite row that falls on this line, if any.
      const int row = static_cast<int>(line) - originY;
      const bool onLine = row >= 0 && row < static_cast<int>(drawHeight);
      for (unsigned dy = onLine ? static_cast<unsigned>(row) : drawHeight;
           dy < drawHeight; dy += drawHeight) {
        const int y = static_cast<int>(line);
        for (unsigned dx = 0; dx < drawWidth; ++dx) {
          const int x = originX + static_cast<int>(dx);
          if (x < static_cast<int>(xStart) || x >= static_cast<int>(xEnd))
            continue;
          const unsigned sampleDx = mosaic ? (dx / mosaicX) * mosaicX : dx;
          const unsigned sampleDy = mosaic ? (dy / mosaicY) * mosaicY : dy;
          int sourceX = 0, sourceY = 0;
          if (affine) {
            sourceX = ((pa * (static_cast<int>(sampleDx) -
                              static_cast<int>(drawWidth / 2u)) +
                        pb * (static_cast<int>(sampleDy) -
                              static_cast<int>(drawHeight / 2u))) >>
                       8) +
                      static_cast<int>(width / 2u);
            sourceY = ((pc * (static_cast<int>(sampleDx) -
                              static_cast<int>(drawWidth / 2u)) +
                        pd * (static_cast<int>(sampleDy) -
                              static_cast<int>(drawHeight / 2u))) >>
                       8) +
                      static_cast<int>(height / 2u);
            if (sourceX < 0 || sourceY < 0 ||
                sourceX >= static_cast<int>(width) ||
                sourceY >= static_cast<int>(height))
              continue;
          } else {
            sourceX = hflip ? static_cast<int>(width - 1u - sampleDx)
                            : static_cast<int>(sampleDx);
            sourceY = vflip ? static_cast<int>(height - 1u - sampleDy)
                            : static_cast<int>(sampleDy);
          }
          const unsigned px = static_cast<unsigned>(sourceX);
          const unsigned py = static_cast<unsigned>(sourceY);
          const unsigned tileX = px / 8u, tileY = py / 8u;
          const unsigned tilesPerRow = oneDimensional ? width / 8u : 32u;
          const unsigned tile =
              tileBase + (tileY * tilesPerRow + tileX) * (color256 ? 2u : 1u);
          const std::size_t tileOffset =
              0x10000u + (static_cast<std::size_t>(tile) * 32u % 0x8000u);
          uint8_t index = 0;
          if (color256)
            index =
                vram[(tileOffset + (py & 7u) * 8u + (px & 7u)) % vram.size()];
          else {
            const uint8_t packed =
                vram[(tileOffset + (py & 7u) * 4u + (px & 7u) / 2u) %
                     vram.size()];
            index =
                static_cast<uint8_t>(((px & 1u) ? packed >> 4u : packed) & 15u);
            if (index) index = static_cast<uint8_t>(index + paletteBank * 16u);
          }
          if (index == 0) continue;
          const std::size_t pixel = static_cast<std::size_t>(y) * kWidth +
                                    static_cast<std::size_t>(x);
          if ((pixelWindow_[pixel] & 0x10u) == 0 ||
              priority > pixelPriority_[pixel])
            continue;
          const uint16_t rawColor = static_cast<uint16_t>(
              palette[0x200u + index * 2u] |
              (uint16_t{palette[0x201u + index * 2u]} << 8u));
          const uint16_t color =
              applyColorEffects(rawColor, 4u, pixel, objectMode == 1u);
          pixelPriority_[pixel] = static_cast<uint8_t>(priority);
          pixelColor_[pixel] = color;
          pixelLayer_[pixel] = 4u;
          const std::size_t out = (static_cast<std::size_t>(y) * kWidth +
                                   static_cast<std::size_t>(x)) *
                                  4u;
          framebuffer_[out] = expand5(color);
          framebuffer_[out + 1] = expand5(color >> 5u);
          framebuffer_[out + 2] = expand5(color >> 10u);
          framebuffer_[out + 3] = 0xFF;
        }
      }
    }
  }
}

void GBAPPU::renderSegment(unsigned line, unsigned xStart, unsigned xEnd) {
  if (line >= kHeight || xStart >= kWidth) return;
  xStart = std::min<unsigned>(xStart, kWidth);
  xEnd = std::min<unsigned>(xEnd, kWidth);
  if (xStart >= xEnd) return;
  const uint16_t backdrop = static_cast<uint16_t>(
      bus_.paletteRam()[0] | (uint16_t{bus_.paletteRam()[1]} << 8u));
  for (unsigned x = xStart; x < xEnd; ++x) {
    const std::size_t pixel = static_cast<std::size_t>(line) * kWidth + x;
    const std::size_t out = pixel * 4u;
    pixelColor_[pixel] = backdrop;
    pixelLayer_[pixel] = 5u;
    pixelPriority_[pixel] = 4u;
    framebuffer_[out] = expand5(backdrop);
    framebuffer_[out + 1u] = expand5(backdrop >> 5u);
    framebuffer_[out + 2u] = expand5(backdrop >> 10u);
    framebuffer_[out + 3u] = 0xFF;
  }

  if ((io16(bus_, kDispCnt) & 0x80u) != 0) {
    for (unsigned x = xStart; x < xEnd; ++x) {
      const std::size_t out =
          (static_cast<std::size_t>(line) * kWidth + x) * 4u;
      framebuffer_[out] = framebuffer_[out + 1u] = framebuffer_[out + 2u] =
          0xFF;
    }
    return;
  }

  buildWindowMask(line, xStart, xEnd);
  // The backdrop can be brightened or darkened too (screen fades).
  for (unsigned x = xStart; x < xEnd; ++x) {
    const std::size_t pixel = static_cast<std::size_t>(line) * kWidth + x;
    const uint16_t color = applyColorEffects(backdrop, 5u, pixel);
    const std::size_t out = pixel * 4u;
    pixelColor_[pixel] = color;
    framebuffer_[out] = expand5(color);
    framebuffer_[out + 1u] = expand5(color >> 5u);
    framebuffer_[out + 2u] = expand5(color >> 10u);
  }
  const unsigned mode = io16(bus_, kDispCnt) & 7u;
  if (mode == 3u || mode == 4u || mode == 5u)
    renderBitmapMode(mode, line, xStart, xEnd);
  else if (mode <= 2u)
    renderBackgrounds(mode, line, xStart, xEnd);
  else {
    for (unsigned x = xStart; x < xEnd; ++x) {
      const std::size_t out =
          (static_cast<std::size_t>(line) * kWidth + x) * 4u;
      framebuffer_[out] = framebuffer_[out + 1u] = framebuffer_[out + 2u] = 0;
    }
  }
  renderSprites(line, xStart, xEnd);
}

void GBAPPU::renderScanline(unsigned line) { renderSegment(line, 0, kWidth); }

void GBAPPU::renderFrame() {
  for (unsigned line = 0; line < kHeight; ++line) renderScanline(line);
}

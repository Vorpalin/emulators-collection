#pragma once

#include "emulators/ppu/nds_video/NDS3DEngine.hh"

#include <array>
#include <cstddef>
#include <cstdint>

class NDSBus;

/// First-pass software renderer for tiled text backgrounds on one DS 2D engine.
/// Pixel format is 0xAARRGGBB; affine backgrounds, sprites, windows and blending
/// are deliberately handled by later renderer stages.
class NDS2DEngine {
 public:
  using Scanline = std::array<uint32_t, 256>;

  explicit NDS2DEngine(bool engineB = false) : engineB_(engineB) {}
  void renderScanline(const NDSBus& bus, unsigned line, Scanline& output,
                      const NDS3DEngine::Scanline* threeDLine = nullptr) const;

 private:
  bool engineB_;
  uint32_t paletteColor(const NDSBus& bus, std::size_t paletteOffset) const;
  bool sampleTextBackground(const NDSBus& bus, unsigned bg, unsigned line,
                            unsigned x, uint32_t& color) const;
  bool sampleBitmapBackground(const NDSBus& bus, unsigned mode, unsigned line,
                              unsigned x, uint32_t& color) const;
  bool sampleAffineBackground(const NDSBus& bus, unsigned bg, unsigned line,
                              unsigned x, uint32_t& color) const;
  bool sampleExtendedAffineBackground(const NDSBus& bus, unsigned bg,
                                      unsigned line, unsigned x,
                                      uint32_t& color) const;
  bool sampleObject(const NDSBus& bus, unsigned line, unsigned x,
                    unsigned& priority, uint32_t& color,
                    bool& objectWindow, bool& bitmapObject) const;
};

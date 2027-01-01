#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

#include "emulators/bus/gba_bus/GBABus.hh"
class GBAPPU {
 public:
  static constexpr int kWidth = 240, kHeight = 160;
  explicit GBAPPU(GBABus& bus) : bus_(bus) {}
  void renderFrame();
  void renderScanline(unsigned line);
  void renderSegment(unsigned line, unsigned xStart, unsigned xEnd);
  const uint8_t* framebuffer() const { return framebuffer_.data(); }

 private:
  void buildWindowMask(unsigned line, unsigned xStart, unsigned xEnd);
  void renderBitmapMode(unsigned mode, unsigned line, unsigned xStart, unsigned xEnd);
  void renderBackgrounds(unsigned mode, unsigned line, unsigned xStart, unsigned xEnd);
  void renderSprites(unsigned line, unsigned xStart, unsigned xEnd);
  uint16_t applyColorEffects(uint16_t color, unsigned layer, std::size_t pixel,
                             bool semiTransparent = false) const;
  static uint8_t expand5(uint16_t value);
  GBABus& bus_;
  std::array<uint8_t, kWidth * kHeight * 4> framebuffer_{};
  std::array<uint8_t, kWidth * kHeight> pixelPriority_{}, pixelWindow_{};
  std::array<uint16_t, kWidth * kHeight> pixelColor_{};
  std::array<uint8_t, kWidth * kHeight> pixelLayer_{};
};

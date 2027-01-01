#pragma once

#include <array>
#include <cstdint>

class NDSBus;
class NDS2DEngine;

/// First-pass dual-screen software video compositor.
/// Each frame is 256x384 pixels in 0xAARRGGBB format (engine A and B).
class NDSVideo {
 public:
  static constexpr unsigned kWidth = 256u;
  static constexpr unsigned kScreenHeight = 192u;
  static constexpr unsigned kFrameHeight = kScreenHeight * 2u;
  using Frame = std::array<uint32_t, kWidth * kFrameHeight>;

  NDSVideo();
  void reset();
  void renderFrame(const NDSBus& bus, Frame& output) const;

 private:
  NDS2DEngine* engineA_;
  NDS2DEngine* engineB_;
};

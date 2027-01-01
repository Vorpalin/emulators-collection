#pragma once

#include <array>
#include <cstdint>
#include <vector>

/// Initial software 3D rasterizer for the Nintendo DS display engine.
/// Vertices are supplied in homogeneous clip space; output is a 256x192
/// ARGB framebuffer with a depth buffer. Geometry FIFO/matrix commands,
/// clipping, texture sampling and translucency are subsequent stages.
class NDS3DEngine {
 public:
  static constexpr unsigned kWidth = 256u;
  static constexpr unsigned kHeight = 192u;
  using Scanline = std::array<uint32_t, kWidth>;
  using Frame = std::array<uint32_t, kWidth * kHeight>;

  struct Vertex {
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;
    float w = 1.0F;
  };

  void reset();
  void beginFrame(uint32_t clearColor = 0u);
  void submitTriangle(const Vertex& a, const Vertex& b, const Vertex& c,
                      uint32_t argb);
  void render();
  const Frame& framebuffer() const { return framebuffer_; }

 private:
  struct Primitive {
    Vertex a;
    Vertex b;
    Vertex c;
    uint32_t color;
  };

  std::vector<Primitive> primitives_;
  Frame framebuffer_{};
  std::array<float, kWidth * kHeight> depth_{};

  void rasterize(const Primitive& primitive);
};

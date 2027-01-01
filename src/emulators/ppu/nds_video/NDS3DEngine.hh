#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

/// Incremental Nintendo DS GX front end and software rasterizer.
/// This is an architectural subset, not yet cycle-accurate hardware.
class NDS3DEngine {
 public:
  static constexpr unsigned kWidth = 256u;
  static constexpr unsigned kHeight = 192u;
  using Scanline = std::array<uint32_t, kWidth>;
  using Frame = std::array<uint32_t, kWidth * kHeight>;
  struct Vertex { float x=0, y=0, z=0, w=1; };

  enum class MatrixMode : uint8_t { Projection=0, Position=1, PositionVector=2, Texture=3 };

  void reset();
  void beginFrame(uint32_t clearColor=0u);
  void submitTriangle(const Vertex&, const Vertex&, const Vertex&, uint32_t argb);
  /// Enqueue one GX command parameter pair; execution occurs in FIFO order.
  bool writeGxCommand(uint8_t command, uint32_t parameter);
  void executeGxFifo();
  std::size_t gxFifoSize() const { return gxFifo_.size(); }
  void render();
  const Frame& framebuffer() const { return framebuffer_; }

 private:
  using Matrix = std::array<float,16>;
  struct GxEntry { uint8_t command; uint32_t parameter; };
  struct Primitive { Vertex a,b,c; uint32_t color; };
  std::deque<GxEntry> gxFifo_;
  std::vector<Primitive> primitives_;
  Frame framebuffer_{};
  std::array<float,kWidth*kHeight> depth_{};
  std::array<Matrix,4> matrices_{};
  std::array<std::vector<Matrix>,4> matrixStacks_{};
  MatrixMode matrixMode_=MatrixMode::Position;
  uint32_t currentColor_=0xFFFFFFFFu;
  uint32_t polygonAttribute_=31u<<16u;
  uint32_t viewport_=0xBFFF0000u;
  unsigned primitiveMode_=0;
  bool primitiveOpen_=false;
  std::vector<Vertex> vertices_;
  Vertex lastObjectVertex_{};

  Matrix& activeMatrix();
  void multiply(const Matrix& rhs);
  Vertex transform(const Vertex& vertex) const;
  void execute(const GxEntry& entry);
  void appendVertex(const Vertex& vertex);
  void rasterize(const Primitive& primitive);
  void rasterizeClipped(const Primitive& primitive);
};

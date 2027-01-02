#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

class NDSBus;

/// Incremental Nintendo DS GX front end and software rasterizer.
/// This is an architectural subset, not yet cycle-accurate hardware.
class NDS3DEngine {
 public:
  static constexpr unsigned kWidth = 256u;
  static constexpr unsigned kHeight = 192u;
  using Scanline = std::array<uint32_t, kWidth>;
  using Frame = std::array<uint32_t, kWidth * kHeight>;
  struct Vertex { float x=0, y=0, z=0, w=1, s=0, t=0; };

  enum class MatrixMode : uint8_t { Projection=0, Position=1, PositionVector=2, Texture=3 };

  void reset();
  void beginFrame(uint32_t clearColor=0u);
  void submitTriangle(const Vertex&, const Vertex&, const Vertex&, uint32_t argb);
  /// Enqueue one GX command parameter pair; execution occurs in FIFO order.
  bool writeGxCommand(uint8_t command, uint32_t parameter);
  void executeGxFifo();
  std::size_t gxFifoSize() const { return gxFifo_.size(); }
  void render();
  /// Connect VRAM and registers. Frames are then drawn on SWAP_BUFFERS only.
  void attach(const NDSBus* bus) { bus_ = bus; }
  /// ARM9 write to the geometry FIFO (04000400h) or a command port.
  bool writePort(uint32_t address, uint32_t value);
  const Frame& framebuffer() const { return framebuffer_; }

 private:
  using Matrix = std::array<float,16>;
  struct GxEntry { uint8_t command; uint32_t parameter; };
  struct Primitive {
    Vertex a,b,c;
    uint32_t color;
    uint32_t texture = 0;
    uint32_t paletteBase = 0;
  };
  static constexpr std::size_t kMaxTriangles = 6144u;
  const NDSBus* bus_ = nullptr;
  std::deque<uint8_t> packedCommands_;
  std::vector<uint32_t> packedParameters_;
  uint32_t textureParameter_ = 0;
  uint32_t paletteBase_ = 0;
  float texcoordS_ = 0;
  float texcoordT_ = 0;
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
  void drainPackedCommands();
  void swapBuffers();
  uint32_t sampleTexture(const Primitive& primitive, float s, float t) const;
  void appendVertex(const Vertex& vertex);
  void rasterize(const Primitive& primitive);
  void rasterizeClipped(const Primitive& primitive);
};

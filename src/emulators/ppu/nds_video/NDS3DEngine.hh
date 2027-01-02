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
  struct Vertex {
    float x=0, y=0, z=0, w=1, s=0, t=0;
    uint32_t color = 0xFFFFFFFFu;
  };

  enum class MatrixMode : uint8_t { Projection=0, Position=1, PositionVector=2, Texture=3 };

  void reset();
  void beginFrame(uint32_t clearColor=0u);
  void submitTriangle(const Vertex&, const Vertex&, const Vertex&, uint32_t argb);
  /// Enqueue one GX command parameter pair; execution occurs in FIFO order.
  bool writeGxCommand(uint8_t command, uint32_t parameter);
  void executeGxFifo();
  /// Advance the 33.513982 MHz geometry-engine clock.
  void advanceCycles(uint32_t cycles);
  std::size_t gxFifoSize() const { return gxFifo_.size() + (commandActive_ ? 1u : 0u); }
  void render();
  /// Latch a pending SWAP_BUFFERS command at the machine's VBlank boundary.
  void onVBlank();
  /// Connect VRAM and registers. Frames are then drawn on SWAP_BUFFERS only.
  void attach(const NDSBus* bus) { bus_ = bus; }
  /// ARM9 write to the geometry FIFO (04000400h) or a command port.
  bool writePort(uint32_t address, uint32_t value);
  /// GXSTAT, RAM_COUNT and matrix result registers (04000600h-040006A3h).
  uint32_t readRegister(uint32_t address) const;
  void writeStatus(uint32_t value, uint32_t mask);
  /// GXSTAT FIFO IRQ conditions are level-triggered, not unconditional.
  bool fifoIrqPending() const {
    const std::size_t total = gxFifo_.size() + (commandActive_ ? 1u : 0u) +
                              packedParameters_.size() + packedCommands_.size();
    const std::size_t queued = total > 4u ? total - 4u : 0u;
    return (irqMode_ == 1u && queued < 128u) ||
           (irqMode_ == 2u && queued == 0u);
  }
  const Frame& framebuffer() const { return framebuffer_; }

 private:
  using Matrix = std::array<float,16>;
  struct GxEntry { uint8_t command; uint32_t parameter; };
  struct Primitive {
    Vertex a,b,c;
    uint32_t attribute = 0;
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
  GxEntry activeCommand_{};
  uint32_t commandCyclesRemaining_ = 0u;
  bool commandActive_ = false;
  bool geometryLocked_ = false;
  std::vector<Primitive> primitives_;
  std::vector<Primitive> pendingPrimitives_;
  Frame framebuffer_{};
  std::array<float,kWidth*kHeight> depth_{};
  std::array<float, 4> positionTestResult_{};
  std::array<float, 3> vectorTestResult_{};
  bool testBusy_ = false;
  bool boxTestResult_ = false;
  std::array<Matrix,4> matrices_{};
  static constexpr unsigned kStackDepth = 31u;
  std::array<Matrix,kStackDepth> positionStack_{};
  std::array<Matrix,kStackDepth> vectorStack_{};
  Matrix projectionStack_{};
  Matrix textureStack_{};
  bool swapPending_ = false;
  uint32_t swapFlags_ = 0u;
  std::array<uint8_t, kWidth * kHeight> polygonIds_{};
  std::array<uint8_t, kWidth * kHeight> edgeCandidates_{};
  std::array<uint8_t, kWidth * kHeight> fogFlags_{};
  std::array<uint8_t, kWidth * kHeight> shadowMask_{};
  unsigned positionPointer_ = 0;
  unsigned projectionPointer_ = 0;
  unsigned texturePointer_ = 0;
  bool stackError_ = false;
  uint32_t irqMode_ = 0;
  MatrixMode matrixMode_=MatrixMode::Position;
  uint32_t currentColor_=0xFFFFFFFFu;
  // POLYGON_ATTR written since the last BEGIN_VTXS.
  uint32_t pendingAttribute_ = 31u << 16u;

  /// Lighting state, in the hardware's 0-31 color range.
  using Vector = std::array<float, 3>;
  using Color = std::array<float, 3>;
  Vector lastNormal_{};
  struct Light {
    Vector direction{};
    Color color{};
  };
  std::array<Light, 4> lights_{};
  Color diffuse_{};
  Color ambient_{};
  Color specular_{};
  Color emission_{};
  bool shininessTableEnabled_ = false;
  std::array<uint8_t, 128> shininess_{};

  Vector transformDirection(uint32_t packed) const;
  void shade(uint32_t packedNormal);
  uint32_t polygonAttribute_=31u<<16u;
  uint32_t viewport_=0xBFFF0000u;
  unsigned primitiveMode_=0;
  bool primitiveOpen_=false;
  std::vector<Vertex> vertices_;
  Vertex lastObjectVertex_{};

  /// Apply an operation to the matrices selected by MTX_MODE.
  void load(const Matrix& value);
  void multiply(const Matrix& rhs, bool includeVector = true);
  void pushMatrix();
  void popMatrix(uint32_t parameter);
  void storeMatrix(uint32_t parameter, bool restore);
  Vertex transform(const Vertex& vertex) const;
  void execute(const GxEntry& entry);
  void drainPackedCommands();
  void swapBuffers();
  void applyEdgeMarking();
  uint32_t sampleTexture(const Primitive& primitive, float s, float t) const;
  void appendVertex(const Vertex& vertex);
  void drawPrimitives();
  void addTriangle(const Vertex& a, const Vertex& b, const Vertex& c);
  void rasterize(const Primitive& primitive);
  void rasterizeClipped(const Primitive& primitive);
};

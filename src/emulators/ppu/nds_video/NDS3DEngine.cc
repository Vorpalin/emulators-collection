#include "emulators/ppu/nds_video/NDS3DEngine.hh"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace {
struct ScreenVertex {
  float x;
  float y;
  float z;
};

bool project(const NDS3DEngine::Vertex& input, ScreenVertex& output) {
  if (!std::isfinite(input.x) || !std::isfinite(input.y) ||
      !std::isfinite(input.z) || !std::isfinite(input.w) ||
      std::abs(input.w) < 1.0e-8F)
    return false;
  const float inverseW = 1.0F / input.w;
  const float x = input.x * inverseW;
  const float y = input.y * inverseW;
  const float z = input.z * inverseW;
  if (x < -1.0F || x > 1.0F || y < -1.0F || y > 1.0F ||
      z < 0.0F || z > 1.0F)
    return false;
  output = {(x * 0.5F + 0.5F) * NDS3DEngine::kWidth,
            (0.5F - y * 0.5F) * NDS3DEngine::kHeight, z};
  return true;
}

float edge(const ScreenVertex& a, const ScreenVertex& b, float x, float y) {
  return (x - a.x) * (b.y - a.y) - (y - a.y) * (b.x - a.x);
}
}  // namespace

void NDS3DEngine::reset() { beginFrame(); }

void NDS3DEngine::beginFrame(uint32_t clearColor) {
  primitives_.clear();
  framebuffer_.fill(clearColor);
  depth_.fill(1.0F);
}

void NDS3DEngine::submitTriangle(const Vertex& a, const Vertex& b,
                                 const Vertex& c, uint32_t argb) {
  if ((argb >> 24u) == 0u) return;
  primitives_.push_back({a, b, c, argb});
}

void NDS3DEngine::render() {
  for (const Primitive& primitive : primitives_) rasterize(primitive);
  primitives_.clear();
}

void NDS3DEngine::rasterize(const Primitive& primitive) {
  ScreenVertex a{}, b{}, c{};
  if (!project(primitive.a, a) || !project(primitive.b, b) ||
      !project(primitive.c, c))
    return;
  const float area = edge(a, b, c.x, c.y);
  if (std::abs(area) < 1.0e-6F) return;

  const int minX = std::max(0, static_cast<int>(
      std::floor(std::min({a.x, b.x, c.x}))));
  const int maxX = std::min(static_cast<int>(kWidth) - 1,
      static_cast<int>(std::ceil(std::max({a.x, b.x, c.x}))));
  const int minY = std::max(0, static_cast<int>(
      std::floor(std::min({a.y, b.y, c.y}))));
  const int maxY = std::min(static_cast<int>(kHeight) - 1,
      static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))));

  for (int y = minY; y <= maxY; ++y) {
    for (int x = minX; x <= maxX; ++x) {
      const float sampleX = static_cast<float>(x) + 0.5F;
      const float sampleY = static_cast<float>(y) + 0.5F;
      const float wa = edge(b, c, sampleX, sampleY) / area;
      const float wb = edge(c, a, sampleX, sampleY) / area;
      const float wc = edge(a, b, sampleX, sampleY) / area;
      if (wa < 0.0F || wb < 0.0F || wc < 0.0F) continue;
      const float z = wa * a.z + wb * b.z + wc * c.z;
      const std::size_t index = static_cast<std::size_t>(y) * kWidth +
                                static_cast<unsigned>(x);
      if (z >= depth_[index]) continue;
      depth_[index] = z;
      framebuffer_[index] = primitive.color;
    }
  }
}

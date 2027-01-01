#include "emulators/ppu/nds_video/NDS3DEngine.hh"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace {
using Matrix = std::array<float,16>;
Matrix identity() {
  Matrix m{}; m[0]=m[5]=m[10]=m[15]=1.0F; return m;
}
int32_t signExtend(uint32_t value,unsigned bits) {
  const uint32_t sign=1u<<(bits-1u);
  return static_cast<int32_t>((value^sign)-sign);
}
struct ScreenVertex { float x,y,z; };
bool project(const NDS3DEngine::Vertex& v, uint32_t viewport, ScreenVertex& out) {
  if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)||
     !std::isfinite(v.w)||std::abs(v.w)<1.0e-8F) return false;
  const float iw=1.0F/v.w, x=v.x*iw,y=v.y*iw,z=v.z*iw;
  const float left = static_cast<float>(viewport & 0xFFu);
  const float top = static_cast<float>((viewport >> 8u) & 0xFFu);
  const float right = static_cast<float>((viewport >> 16u) & 0xFFu);
  const float bottom = static_cast<float>((viewport >> 24u) & 0xFFu);
  out={left + (x*.5F+.5F)*(right-left+1.0F),
       top + (.5F-y*.5F)*(bottom-top+1.0F),z};
  return true;
}
float edge(const ScreenVertex&a,const ScreenVertex&b,float x,float y) {
  return (x-a.x)*(b.y-a.y)-(y-a.y)*(b.x-a.x);
}
}
void NDS3DEngine::reset() {
  for(auto& m:matrices_) m=identity();
  for(auto& s:matrixStacks_) s.clear();
  gxFifo_.clear(); primitives_.clear(); vertices_.clear();
  primitiveOpen_=false; currentColor_=0xFFFFFFFFu; polygonAttribute_=31u<<16u;
  lastObjectVertex_={}; viewport_=0xBFFF0000u;
  matrixMode_=MatrixMode::Position; beginFrame();
}
void NDS3DEngine::beginFrame(uint32_t clear) {
  primitives_.clear(); framebuffer_.fill(clear); depth_.fill(1.0F);
}
NDS3DEngine::Matrix& NDS3DEngine::activeMatrix() {
  return matrices_[static_cast<unsigned>(matrixMode_)];
}
void NDS3DEngine::multiply(const Matrix& rhs) {
  const Matrix lhs=activeMatrix(); Matrix out{};
  for(unsigned r=0;r<4;++r) for(unsigned c=0;c<4;++c)
    for(unsigned k=0;k<4;++k) out[r*4+c]+=lhs[r*4+k]*rhs[k*4+c];
  activeMatrix()=out;
}
NDS3DEngine::Vertex NDS3DEngine::transform(const Vertex& v) const {
  const Matrix& model=matrices_[static_cast<unsigned>(MatrixMode::Position)];
  const Matrix& projection=matrices_[static_cast<unsigned>(MatrixMode::Projection)];
  const float p[4]={v.x,v.y,v.z,v.w}; float world[4]{},clip[4]{};
  for(unsigned r=0;r<4;++r) for(unsigned c=0;c<4;++c)
    world[r]+=model[r*4+c]*p[c];
  for(unsigned r=0;r<4;++r) for(unsigned c=0;c<4;++c)
    clip[r]+=projection[r*4+c]*world[c];
  return {clip[0],clip[1],clip[2],clip[3]};
}
bool NDS3DEngine::writeGxCommand(uint8_t command,uint32_t parameter) {
  if(gxFifo_.size()>=256u) return false;
  gxFifo_.push_back({command,parameter}); return true;
}
void NDS3DEngine::executeGxFifo() {
  const auto parameterCount = [](uint8_t command) -> std::size_t {
    switch (command) {
      case 0x16u: case 0x18u: return 16u;
      case 0x17u: case 0x19u: return 12u;
      case 0x1Au: return 9u;
      case 0x1Bu: case 0x1Cu: return 3u;
      case 0x23u: return 2u;
      default: return 1u;
    }
  };
  while (!gxFifo_.empty()) {
    const uint8_t command = gxFifo_.front().command;
    const std::size_t count = parameterCount(command);
    if (gxFifo_.size() < count) break;
    bool complete = true;
    for (std::size_t i = 1u; i < count; ++i) {
      if (gxFifo_[i].command != command) { complete = false; break; }
    }
    if (!complete) break;
    const auto entry = gxFifo_.front();
    gxFifo_.pop_front();
    execute(entry);
  }
}
void NDS3DEngine::execute(const GxEntry& e) {
  const uint32_t p=e.parameter;
  switch(e.command) {
    case 0x10: matrixMode_=static_cast<MatrixMode>(p&3u); break;
    case 0x11: {
      auto& stack = matrixStacks_[static_cast<unsigned>(matrixMode_)];
      const std::size_t limit =
          matrixMode_ == MatrixMode::Projection ? 1u : 31u;
      if (stack.size() < limit) stack.push_back(activeMatrix());
      break;
    }
    case 0x12: { auto& s=matrixStacks_[static_cast<unsigned>(matrixMode_)];
      if(!s.empty()) { activeMatrix()=s.back(); s.pop_back(); } break; }
    case 0x15: activeMatrix()=identity(); break;
    case 0x16: case 0x17: case 0x18: case 0x19: case 0x1A: {
      const std::size_t count = e.command == 0x16u || e.command == 0x18u
                                    ? 16u
                                    : e.command == 0x17u || e.command == 0x19u
                                          ? 12u : 9u;
      std::array<float, 16> values{};
      const auto fixed = [](uint32_t raw) {
        return static_cast<float>(static_cast<int32_t>(raw)) / 4096.0F;
      };
      values[0] = fixed(p);
      for (std::size_t i = 1u; i < count; ++i) {
        values[i] = fixed(gxFifo_.front().parameter);
        gxFifo_.pop_front();
      }
      Matrix matrix = identity();
      if (count == 16u) {
        for (std::size_t i = 0u; i < 16u; ++i) matrix[i] = values[i];
      } else if (count == 12u) {
        for (std::size_t row = 0u; row < 3u; ++row)
          for (std::size_t column = 0u; column < 4u; ++column)
            matrix[row * 4u + column] = values[row * 4u + column];
      } else {
        for (std::size_t row = 0u; row < 3u; ++row)
          for (std::size_t column = 0u; column < 3u; ++column)
            matrix[row * 4u + column] = values[row * 3u + column];
      }
      if (e.command == 0x16u || e.command == 0x17u)
        activeMatrix() = matrix;
      else
        multiply(matrix);
      break;
    }
    case 0x1B: { Matrix m=identity(); m[0]=static_cast<int32_t>(p)/4096.0F;
      // SCALE consumes its remaining components as subsequent FIFO words.
      if(!gxFifo_.empty() && gxFifo_.front().command==0x1B) {
        m[5]=static_cast<int32_t>(gxFifo_.front().parameter)/4096.0F; gxFifo_.pop_front();
      }
      if(!gxFifo_.empty() && gxFifo_.front().command==0x1B) {
        m[10]=static_cast<int32_t>(gxFifo_.front().parameter)/4096.0F; gxFifo_.pop_front();
      }
      multiply(m); break; }
    case 0x1C: { Matrix m=identity(); m[3]=static_cast<int32_t>(p)/4096.0F;
      if(!gxFifo_.empty()&&gxFifo_.front().command==0x1C){m[7]=static_cast<int32_t>(gxFifo_.front().parameter)/4096.0F;gxFifo_.pop_front();}
      if(!gxFifo_.empty()&&gxFifo_.front().command==0x1C){m[11]=static_cast<int32_t>(gxFifo_.front().parameter)/4096.0F;gxFifo_.pop_front();}
      multiply(m); break; }
    case 0x20: { const unsigned r=p&31u,g=(p>>5u)&31u,b=(p>>10u)&31u;
      currentColor_=0xFF000000u|((r*255u/31u)<<16u)|((g*255u/31u)<<8u)|(b*255u/31u); break; }
    case 0x29: polygonAttribute_=p; break;
    case 0x60: viewport_=p; break;
    case 0x40: primitiveMode_=p&3u; primitiveOpen_=true; vertices_.clear(); break;
    case 0x41: primitiveOpen_=false; vertices_.clear(); break;
    case 0x23: { // VTX_16: signed 12.4 X/Y then signed 12.4 Z.
      const int32_t x=signExtend(p&0xFFFFu,16u);
      const int32_t y=signExtend(p>>16u,16u);
      int32_t z=0;
      if(!gxFifo_.empty()&&gxFifo_.front().command==0x23){z=signExtend(gxFifo_.front().parameter&0xFFFFu,16u);gxFifo_.pop_front();}
      appendVertex({x/16.0F,y/16.0F,z/16.0F,1.0F});
      break; }
    case 0x24: {
      const int32_t x = signExtend(p & 0x3FFu, 10u);
      const int32_t y = signExtend((p >> 10u) & 0x3FFu, 10u);
      const int32_t z = signExtend((p >> 20u) & 0x3FFu, 10u);
      appendVertex({x / 8.0F, y / 8.0F, z / 8.0F, 1.0F});
      break;
    }
    case 0x25: { // VTX_XY retains the previous object's Z coordinate.
      const int32_t x = signExtend(p & 0xFFFFu, 16u);
      const int32_t y = signExtend(p >> 16u, 16u);
      appendVertex({x / 16.0F, y / 16.0F, lastObjectVertex_.z, 1.0F});
      break;
    }
    case 0x26: { // VTX_XZ retains the previous object's Y coordinate.
      const int32_t x = signExtend(p & 0xFFFFu, 16u);
      const int32_t z = signExtend(p >> 16u, 16u);
      appendVertex({x / 16.0F, lastObjectVertex_.y, z / 16.0F, 1.0F});
      break;
    }
    case 0x27: { // VTX_YZ retains the previous object's X coordinate.
      const int32_t y = signExtend(p & 0xFFFFu, 16u);
      const int32_t z = signExtend(p >> 16u, 16u);
      appendVertex({lastObjectVertex_.x, y / 16.0F, z / 16.0F, 1.0F});
      break;
    }
    case 0x28: {
      lastObjectVertex_.x += signExtend(p & 0x1FFu, 9u) / 8.0F;
      lastObjectVertex_.y += signExtend((p >> 9u) & 0x1FFu, 9u) / 8.0F;
      lastObjectVertex_.z += signExtend((p >> 18u) & 0x1FFu, 9u) / 8.0F;
      appendVertex(lastObjectVertex_);
      break;
    }
    default: break;
  }
}
void NDS3DEngine::appendVertex(const Vertex& objectVertex) {
  lastObjectVertex_ = objectVertex;
  if (!primitiveOpen_) return;
  vertices_.push_back(transform(objectVertex));
  if (primitiveMode_ == 0u && vertices_.size() >= 3u) {
    const std::size_t n = vertices_.size();
    submitTriangle(vertices_[n - 3u], vertices_[n - 2u], vertices_[n - 1u], currentColor_);
  } else if (primitiveMode_ == 1u && vertices_.size() >= 4u) {
    const std::size_t n = vertices_.size();
    submitTriangle(vertices_[n - 4u], vertices_[n - 3u], vertices_[n - 2u], currentColor_);
    submitTriangle(vertices_[n - 4u], vertices_[n - 2u], vertices_[n - 1u], currentColor_);
    vertices_.clear();
  } else if (primitiveMode_ == 2u && vertices_.size() >= 3u) {
    const std::size_t n = vertices_.size();
    if ((n & 1u) != 0u)
      submitTriangle(vertices_[n - 3u], vertices_[n - 2u], vertices_[n - 1u], currentColor_);
    else
      submitTriangle(vertices_[n - 2u], vertices_[n - 3u], vertices_[n - 1u], currentColor_);
  }
}
void NDS3DEngine::submitTriangle(const Vertex&a,const Vertex&b,const Vertex&c,uint32_t color) {
  const unsigned alpha=(polygonAttribute_>>16u)&31u;
  if(alpha==0u) return;
  color=(color&0x00FFFFFFu)|((alpha*255u/31u)<<24u);
  primitives_.push_back({a,b,c,color});
}
void NDS3DEngine::render() { executeGxFifo(); for(const auto&p:primitives_) rasterize(p); primitives_.clear(); }
void NDS3DEngine::rasterize(const Primitive& primitive) {
  // Clip in homogeneous coordinates before perspective division. Rejecting a
  // whole triangle because one vertex is outside the view volume loses valid
  // visible portions of polygons crossing the near/far or side planes.
  std::vector<Vertex> polygon{primitive.a, primitive.b, primitive.c};
  const auto distance = [](const Vertex& v, unsigned plane) {
    switch (plane) {
      case 0u: return v.x + v.w; // left
      case 1u: return v.w - v.x; // right
      case 2u: return v.y + v.w; // bottom
      case 3u: return v.w - v.y; // top
      case 4u: return v.z;       // near
      default: return v.w - v.z; // far
    }
  };
  for (unsigned plane = 0u; plane < 6u && !polygon.empty(); ++plane) {
    std::vector<Vertex> clipped;
    clipped.reserve(polygon.size() + 1u);
    Vertex previous = polygon.back();
    float previousDistance = distance(previous, plane);
    bool previousInside = previousDistance >= 0.0F;
    for (const Vertex& current : polygon) {
      const float currentDistance = distance(current, plane);
      const bool currentInside = currentDistance >= 0.0F;
      if (currentInside != previousInside) {
        const float denominator = previousDistance - currentDistance;
        if (std::abs(denominator) > 1.0e-8F) {
          const float t = previousDistance / denominator;
          clipped.push_back({
              previous.x + (current.x - previous.x) * t,
              previous.y + (current.y - previous.y) * t,
              previous.z + (current.z - previous.z) * t,
              previous.w + (current.w - previous.w) * t});
        }
      }
      if (currentInside) clipped.push_back(current);
      previous = current;
      previousDistance = currentDistance;
      previousInside = currentInside;
    }
    polygon = std::move(clipped);
  }
  if (polygon.size() < 3u) return;
  for (std::size_t i = 1u; i + 1u < polygon.size(); ++i) {
    rasterizeClipped({polygon[0], polygon[i], polygon[i + 1u],
                      primitive.color});
  }
}

void NDS3DEngine::rasterizeClipped(const Primitive& p) {
  ScreenVertex a{}, b{}, c{};
  if (!project(p.a, viewport_, a) || !project(p.b, viewport_, b) ||
      !project(p.c, viewport_, c)) return;
  const float area = edge(a, b, c.x, c.y);
  if (std::abs(area) < 1e-6F) return;
  const int minX = std::max(
      0, static_cast<int>(std::floor(std::min({a.x, b.x, c.x}))));
  const int maxX = std::min(
      static_cast<int>(kWidth) - 1,
      static_cast<int>(std::ceil(std::max({a.x, b.x, c.x}))));
  const int minY = std::max(
      0, static_cast<int>(std::floor(std::min({a.y, b.y, c.y}))));
  const int maxY = std::min(
      static_cast<int>(kHeight) - 1,
      static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))));
  for (int y = minY; y <= maxY; ++y) {
    for (int x = minX; x <= maxX; ++x) {
      const float sx = static_cast<float>(x) + 0.5F;
      const float sy = static_cast<float>(y) + 0.5F;
      const float wa = edge(b, c, sx, sy) / area;
      const float wb = edge(c, a, sx, sy) / area;
      const float wc = edge(a, b, sx, sy) / area;
      if (wa < 0.0F || wb < 0.0F || wc < 0.0F) continue;
      const float z = wa * a.z + wb * b.z + wc * c.z;
      const std::size_t index =
          static_cast<std::size_t>(y) * kWidth + static_cast<unsigned>(x);
      if (z >= depth_[index]) continue;
      depth_[index] = z;
      framebuffer_[index] = p.color;
    }
  }
}

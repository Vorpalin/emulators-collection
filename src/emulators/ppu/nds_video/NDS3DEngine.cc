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
bool project(const NDS3DEngine::Vertex& v,ScreenVertex& out) {
  if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)||
     !std::isfinite(v.w)||std::abs(v.w)<1.0e-8F) return false;
  const float iw=1.0F/v.w, x=v.x*iw,y=v.y*iw,z=v.z*iw;
  out={(x*.5F+.5F)*NDS3DEngine::kWidth,
       (.5F-y*.5F)*NDS3DEngine::kHeight,z};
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
  while(!gxFifo_.empty()) { const auto e=gxFifo_.front(); gxFifo_.pop_front(); execute(e); }
}
void NDS3DEngine::execute(const GxEntry& e) {
  const uint32_t p=e.parameter;
  switch(e.command) {
    case 0x10: matrixMode_=static_cast<MatrixMode>(p&3u); break;
    case 0x11: { auto& s=matrixStacks_[static_cast<unsigned>(matrixMode_)];
      if(s.size()<((matrixMode_==MatrixMode::Projection)?1u:31u)) s.push_back(activeMatrix()); break; }
    case 0x12: { auto& s=matrixStacks_[static_cast<unsigned>(matrixMode_)];
      if(!s.empty()) { activeMatrix()=s.back(); s.pop_back(); } break; }
    case 0x15: activeMatrix()=identity(); break;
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
    case 0x40: primitiveMode_=p&3u; primitiveOpen_=true; vertices_.clear(); break;
    case 0x41: primitiveOpen_=false; vertices_.clear(); break;
    case 0x23: { // VTX_16: signed 12.4 X/Y then signed 12.4 Z.
      const int32_t x=signExtend(p&0xFFFFu,16u);
      const int32_t y=signExtend(p>>16u,16u);
      int32_t z=0;
      if(!gxFifo_.empty()&&gxFifo_.front().command==0x23){z=signExtend(gxFifo_.front().parameter&0xFFFFu,16u);gxFifo_.pop_front();}
      Vertex v=transform({x/16.0F,y/16.0F,z/16.0F,1.0F});
      if(primitiveOpen_) {
        vertices_.push_back(v);
        if(primitiveMode_==0u && vertices_.size()>=3u) {
          submitTriangle(vertices_[vertices_.size()-3],vertices_[vertices_.size()-2],vertices_.back(),currentColor_);
        } else if(primitiveMode_==1u && vertices_.size()>=4u) {
          const auto n=vertices_.size();
          submitTriangle(vertices_[n-4],vertices_[n-3],vertices_[n-2],currentColor_);
          submitTriangle(vertices_[n-4],vertices_[n-2],vertices_[n-1],currentColor_);
          vertices_.clear();
        } else if(primitiveMode_==2u && vertices_.size()>=3u) {
          const auto n=vertices_.size();
          if((n&1u)!=0u) submitTriangle(vertices_[n-3],vertices_[n-2],vertices_[n-1],currentColor_);
          else submitTriangle(vertices_[n-2],vertices_[n-3],vertices_[n-1],currentColor_);
        }
      } break; }
    default: break;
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
  if (!project(p.a, a) || !project(p.b, b) || !project(p.c, c)) return;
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

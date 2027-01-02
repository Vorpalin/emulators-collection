#include "emulators/ppu/nds_video/NDS3DEngine.hh"

#include "emulators/bus/nds_bus/NDSBus.hh"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <utility>

namespace {
using Matrix = std::array<float,16>;
NDS3DEngine::Vertex objectVertex(float x, float y, float z) {
  return {x, y, z, 1.0F};
}
Matrix identity() {
  Matrix m{}; m[0]=m[5]=m[10]=m[15]=1.0F; return m;
}
Matrix inverseTranspose3x3(const Matrix& source) {
  const float a=source[0], b=source[1], c=source[2];
  const float d=source[4], e=source[5], f=source[6];
  const float g=source[8], h=source[9], i=source[10];
  const float A=e*i-f*h, B=f*g-d*i, C=d*h-e*g;
  const float determinant=a*A+b*B+c*C;
  Matrix result=identity();
  if (std::abs(determinant) < 1.0e-8F) return result;
  const float inv=1.0F/determinant;
  // Cofactor matrix is the inverse-transpose of the source 3x3.
  result[0]=A*inv; result[1]=B*inv; result[2]=C*inv;
  result[4]=(c*h-b*i)*inv; result[5]=(a*i-c*g)*inv;
  result[6]=(b*g-a*h)*inv;
  result[8]=(b*f-c*e)*inv; result[9]=(c*d-a*f)*inv;
  result[10]=(a*e-b*d)*inv;
  return result;
}
int32_t signExtend(uint32_t value,unsigned bits) {
  const uint32_t sign=1u<<(bits-1u);
  return static_cast<int32_t>((value^sign)-sign);
}
struct ScreenVertex { float x,y,z,iw,s,t; uint32_t color; };
std::array<float, 3> components(uint32_t rgb) {
  return {static_cast<float>(rgb & 31u),
          static_cast<float>((rgb >> 5u) & 31u),
          static_cast<float>((rgb >> 10u) & 31u)};
}
uint32_t lerpColor(uint32_t from, uint32_t to, float t) {
  uint32_t result = 0;
  for (unsigned shift = 0; shift < 32u; shift += 8u) {
    const auto a = static_cast<float>((from >> shift) & 0xFFu);
    const auto b = static_cast<float>((to >> shift) & 0xFFu);
    result |= static_cast<uint32_t>(a + (b - a) * t + 0.5F) << shift;
  }
  return result;
}
// Hardware alpha blend: source weight is (alpha + 1) / 32.
uint32_t blend(uint32_t source, uint32_t destination) {
  const uint32_t alpha = source >> 24u;
  const uint32_t weight = (alpha * 31u + 127u) / 255u + 1u;
  uint32_t result = std::max(alpha, destination >> 24u) << 24u;
  for (unsigned shift = 0; shift < 24u; shift += 8u)
    result |= ((((source >> shift) & 0xFFu) * weight +
                ((destination >> shift) & 0xFFu) * (32u - weight)) /
               32u)
              << shift;
  return result;
}
std::size_t parameterCount(uint8_t command) {
  switch (command) {
    case 0x16u: case 0x18u: return 16u;
    case 0x17u: case 0x19u: return 12u;
    case 0x1Au: return 9u;
    case 0x1Bu: case 0x1Cu: case 0x70u: return 3u;
    case 0x23u: case 0x71u: return 2u;
    case 0x34u: return 32u;
    case 0x00u: case 0x11u: case 0x15u: case 0x41u: return 0u;
    case 0x10u: case 0x12u: case 0x13u: case 0x14u:
    case 0x20u: case 0x21u: case 0x22u: case 0x24u:
    case 0x25u: case 0x26u: case 0x27u: case 0x28u:
    case 0x29u: case 0x2Au: case 0x2Bu: case 0x30u:
    case 0x31u: case 0x32u: case 0x33u: case 0x40u:
    case 0x50u: case 0x60u: case 0x72u: return 1u;
    default: return 0u;
  }
}
uint32_t commandCycles(uint8_t command, uint32_t attribute,
                       unsigned matrixMode) {
  switch (command) {
    case 0x10u: return 1u;
    case 0x11u: case 0x13u: return 17u;
    case 0x12u: case 0x14u: return 36u;
    case 0x15u: return 19u;
    case 0x16u: return 34u;
    case 0x17u: return 30u;
    case 0x18u: return matrixMode == 2u ? 65u : 35u;
    case 0x19u: return matrixMode == 2u ? 61u : 31u;
    case 0x1Au: return matrixMode == 2u ? 58u : 28u;
    case 0x1Bu: return 22u;
    case 0x1Cu: return matrixMode == 2u ? 52u : 22u;
    case 0x20u: case 0x22u: case 0x29u: case 0x2Au:
    case 0x2Bu: case 0x33u: case 0x40u: case 0x41u:
    case 0x60u: return 1u;
    case 0x21u: return 9u + std::min(3u, static_cast<unsigned>(
        std::popcount(attribute & 15u)));
    case 0x23u: return 9u;
    case 0x24u: case 0x25u: case 0x26u: case 0x27u:
    case 0x28u: return 8u;
    case 0x30u: case 0x31u: return 4u;
    case 0x32u: return 6u;
    case 0x34u: return 32u;
    case 0x50u: return 392u;
    case 0x70u: return 103u;
    case 0x71u: return 9u;
    case 0x72u: return 5u;
    default: return 1u;
  }
}
uint32_t rgb555(uint16_t color, uint32_t alpha) {
  const auto widen = [](uint32_t value) { return (value & 31u) * 255u / 31u; };
  return (alpha << 24u) | (widen(color) << 16u) | (widen(color >> 5u) << 8u) |
         widen(color >> 10u);
}
uint32_t modulate(uint32_t texel, uint32_t color) {
  uint32_t result = 0;
  for (unsigned shift = 0; shift < 32u; shift += 8u)
    result |= (((texel >> shift) & 0xFFu) * ((color >> shift) & 0xFFu) / 255u)
              << shift;
  return result;
}
bool project(const NDS3DEngine::Vertex& v, uint32_t viewport, ScreenVertex& out) {
  if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)||
     !std::isfinite(v.w)||std::abs(v.w)<1.0e-8F) return false;
  const float iw=1.0F/v.w, x=v.x*iw,y=v.y*iw,z=v.z*iw;
  const float left = static_cast<float>(viewport & 0xFFu);
  const float top = static_cast<float>((viewport >> 8u) & 0xFFu);
  const float right = static_cast<float>((viewport >> 16u) & 0xFFu);
  const float bottom = static_cast<float>((viewport >> 24u) & 0xFFu);
  out={left + (x*.5F+.5F)*(right-left+1.0F),
       top + (.5F-y*.5F)*(bottom-top+1.0F),z,iw,v.s*iw,v.t*iw,v.color};
  return true;
}
float edge(const ScreenVertex&a,const ScreenVertex&b,float x,float y) {
  return (x-a.x)*(b.y-a.y)-(y-a.y)*(b.x-a.x);
}
}
void NDS3DEngine::reset() {
  for(auto& m:matrices_) m=identity();
  positionStack_.fill(identity()); vectorStack_.fill(identity());
  projectionStack_=identity(); textureStack_=identity();
  positionPointer_=0; projectionPointer_=0; texturePointer_=0;
  stackError_=false; irqMode_=0;
  testBusy_ = false; boxTestResult_ = false;
  positionTestResult_.fill(0.0F); vectorTestResult_.fill(0.0F);
  gxFifo_.clear(); primitives_.clear(); pendingPrimitives_.clear(); vertices_.clear();
  swapPending_ = false; swapFlags_ = 0u;
  polygonIds_.fill(0u); edgeCandidates_.fill(0u);
  fogFlags_.fill(0u); shadowMask_.fill(0u);
  primitiveOpen_=false; currentColor_=0xFFFFFFFFu; polygonAttribute_=31u<<16u;
  pendingAttribute_=31u<<16u;
  lights_={}; diffuse_={}; ambient_={}; specular_={}; emission_={};
  shininessTableEnabled_=false; shininess_.fill(0);
  lastObjectVertex_={}; viewport_=0xBFFF0000u;
  packedCommands_.clear(); packedParameters_.clear();
  commandActive_ = false; commandCyclesRemaining_ = 0u;
  geometryLocked_ = false;
  textureParameter_=0; paletteBase_=0; texcoordS_=0; texcoordT_=0;
  lastNormal_ = {};
  matrixMode_=MatrixMode::Position; beginFrame();
}
void NDS3DEngine::beginFrame(uint32_t clear) {
  primitives_.clear(); framebuffer_.fill(clear); depth_.fill(1.0F);
  polygonIds_.fill(0u); fogFlags_.fill(0u); shadowMask_.fill(0u);
}
void NDS3DEngine::load(const Matrix& value) {
  const auto mode = static_cast<unsigned>(matrixMode_);
  matrices_[mode] = value;
  if (matrixMode_ == MatrixMode::PositionVector) {
    matrices_[1] = value;
    matrices_[2] = inverseTranspose3x3(value);
  }
}
void NDS3DEngine::multiply(const Matrix& rhs, bool includeVector) {
  static_cast<void>(includeVector);
  const auto apply = [this, &rhs](unsigned index) {
    const Matrix lhs = matrices_[index];
    Matrix out{};
    for (unsigned r = 0; r < 4; ++r)
      for (unsigned c = 0; c < 4; ++c)
        for (unsigned k = 0; k < 4; ++k)
          out[r * 4 + c] += lhs[r * 4 + k] * rhs[k * 4 + c];
    matrices_[index] = out;
  };
  if (matrixMode_ == MatrixMode::PositionVector) {
    apply(1u);
    // Normals and light directions use the inverse-transpose of the
    // position transform. Translation is discarded by the 3x3 helper.
    const Matrix directional = inverseTranspose3x3(rhs);
    const Matrix saved = matrices_[2];
    Matrix out{};
    for (unsigned r=0;r<4u;++r)
      for (unsigned c=0;c<4u;++c)
        for (unsigned k=0;k<4u;++k)
          out[r*4u+c] += saved[r*4u+k] * directional[k*4u+c];
    matrices_[2] = out;
  } else {
    apply(static_cast<unsigned>(matrixMode_));
  }
}
void NDS3DEngine::pushMatrix() {
  if (matrixMode_ == MatrixMode::Projection ||
      matrixMode_ == MatrixMode::Texture) {
    const bool projection = matrixMode_ == MatrixMode::Projection;
    unsigned& pointer = projection ? projectionPointer_ : texturePointer_;
    if (pointer != 0u) {
      stackError_ = true;
      return;
    }
    (projection ? projectionStack_ : textureStack_) =
        matrices_[projection ? 0u : 3u];
    pointer = 1u;
    return;
  }
  if (positionPointer_ >= kStackDepth) {
    stackError_ = true;
    return;
  }
  positionStack_[positionPointer_] = matrices_[1];
  vectorStack_[positionPointer_] = matrices_[2];
  ++positionPointer_;
}
void NDS3DEngine::popMatrix(uint32_t parameter) {
  if (matrixMode_ == MatrixMode::Projection ||
      matrixMode_ == MatrixMode::Texture) {
    const bool projection = matrixMode_ == MatrixMode::Projection;
    unsigned& pointer = projection ? projectionPointer_ : texturePointer_;
    if (pointer == 0u) {
      stackError_ = true;
      return;
    }
    matrices_[projection ? 0u : 3u] =
        projection ? projectionStack_ : textureStack_;
    pointer = 0u;
    return;
  }
  // The position stack takes a signed 6-bit level count.
  const int target = static_cast<int>(positionPointer_) -
                     signExtend(parameter & 0x3Fu, 6u);
  if (target < 0 || target >= static_cast<int>(kStackDepth)) {
    stackError_ = true;
    return;
  }
  positionPointer_ = static_cast<unsigned>(target);
  matrices_[1] = positionStack_[positionPointer_];
  matrices_[2] = vectorStack_[positionPointer_];
}
void NDS3DEngine::storeMatrix(uint32_t parameter, bool restore) {
  if (matrixMode_ == MatrixMode::Projection ||
      matrixMode_ == MatrixMode::Texture) {
    const bool projection = matrixMode_ == MatrixMode::Projection;
    Matrix& saved = projection ? projectionStack_ : textureStack_;
    Matrix& current = matrices_[projection ? 0u : 3u];
    (restore ? current : saved) = restore ? saved : current;
    return;
  }
  const unsigned index = parameter & 31u;
  if (index >= kStackDepth) {
    stackError_ = true;
    return;
  }
  if (restore) {
    matrices_[1] = positionStack_[index];
    matrices_[2] = vectorStack_[index];
  } else {
    positionStack_[index] = matrices_[1];
    vectorStack_[index] = matrices_[2];
  }
}
uint32_t NDS3DEngine::readRegister(uint32_t address) const {
  const auto fixed = [](float value) {
    return static_cast<uint32_t>(
        static_cast<int64_t>(std::lround(value * 4096.0F)));
  };
  if (address == 0x04000600u) {
    // FIFO empty (bit 26) and less than half full (bit 25).
    const std::size_t total = gxFifo_.size() + (commandActive_ ? 1u : 0u) +
                              packedParameters_.size() + packedCommands_.size();
    const std::size_t queued = total > 4u ? total - 4u : 0u;
    const bool empty = queued == 0u;
    const bool lessThanHalfFull = queued < 128u;
    const bool busy = total != 0u || primitiveOpen_ || swapPending_ ||
                      commandActive_ || geometryLocked_ || testBusy_ ||
                      !primitives_.empty() || !pendingPrimitives_.empty();
    const uint32_t count = static_cast<uint32_t>(
        std::min<std::size_t>(queued, 256u));
    return (testBusy_ ? 1u : 0u) | (boxTestResult_ ? 1u << 1u : 0u) |
           ((positionPointer_ & 31u) << 8u) |
           ((projectionPointer_ & 1u) << 13u) |
           (stackError_ ? 1u << 15u : 0u) | (count << 16u) |
           (lessThanHalfFull ? 1u << 25u : 0u) |
           (empty ? 1u << 26u : 0u) | (busy ? 1u << 27u : 0u) |
           ((irqMode_ & 3u) << 30u);
  }
  if (address == 0x04000604u) {
    const auto polygons = static_cast<uint32_t>(
        std::min<std::size_t>(primitives_.size(), 2048u));
    return polygons | (std::min(polygons * 3u, 6144u) << 16u);
  }
  if (address >= 0x04000620u && address < 0x04000630u) {
    const unsigned i = (address - 0x04000620u) / 4u;
    return static_cast<uint32_t>(static_cast<int32_t>(
        std::lround(positionTestResult_[i] * 4096.0F)));
  }
  if (address == 0x04000630u) {
    const auto fixed16 = [](float value) {
      return static_cast<uint16_t>(static_cast<int16_t>(
          std::lround(value * 4096.0F)));
    };
    return fixed16(vectorTestResult_[0]) |
           (uint32_t{fixed16(vectorTestResult_[1])} << 16u);
  }
  if (address == 0x04000634u) {
    return static_cast<uint16_t>(static_cast<int16_t>(
        std::lround(vectorTestResult_[2] * 4096.0F)));
  }
  // Results are read in the row-vector layout used by the load commands.
  if (address >= 0x04000640u && address < 0x04000680u) {
    const unsigned i = (address - 0x04000640u) / 4u;
    const unsigned row = i % 4u, column = i / 4u;
    float value = 0.0F;
    for (unsigned k = 0; k < 4u; ++k)
      value += matrices_[0][row * 4u + k] * matrices_[1][k * 4u + column];
    return fixed(value);
  }
  if (address >= 0x04000680u && address < 0x040006A4u) {
    const unsigned i = (address - 0x04000680u) / 4u;
    return fixed(matrices_[2][(i % 3u) * 4u + i / 3u]);
  }
  return 0u;
}
void NDS3DEngine::writeStatus(uint32_t value, uint32_t mask) {
  // Writing 1 to bit 15 clears the error and resets the projection stack.
  if ((value & mask & (1u << 15u)) != 0u) {
    stackError_ = false;
    projectionPointer_ = 0;
    texturePointer_ = 0;
  }
  const uint32_t irqMask = mask >> 30u;
  irqMode_ = (irqMode_ & ~irqMask) | ((value >> 30u) & irqMask);
}
NDS3DEngine::Vertex NDS3DEngine::transform(const Vertex& v) const {
  const Matrix& model=matrices_[static_cast<unsigned>(MatrixMode::Position)];
  const Matrix& projection=matrices_[static_cast<unsigned>(MatrixMode::Projection)];
  const float p[4]={v.x,v.y,v.z,v.w}; float world[4]{},clip[4]{};
  for(unsigned r=0;r<4;++r) for(unsigned c=0;c<4;++c)
    world[r]+=model[r*4+c]*p[c];
  for(unsigned r=0;r<4;++r) for(unsigned c=0;c<4;++c)
    clip[r]+=projection[r*4+c]*world[c];
  return {clip[0],clip[1],clip[2],clip[3],v.s,v.t,v.color};
}
bool NDS3DEngine::writeGxCommand(uint8_t command, uint32_t parameter) {
  const std::size_t total = gxFifo_.size() + (commandActive_ ? 1u : 0u);
  if (total >= 260u) return false;
  gxFifo_.push_back({command, parameter});
  executeGxFifo();
  return true;
}
void NDS3DEngine::executeGxFifo() {
  if (commandActive_ || geometryLocked_ || swapPending_ || gxFifo_.empty())
    return;
  const uint8_t command = gxFifo_.front().command;
  const std::size_t count = std::max<std::size_t>(1u, parameterCount(command));
  if (gxFifo_.size() < count) return;
  for (std::size_t i = 1u; i < count; ++i)
    if (gxFifo_[i].command != command) return;
  activeCommand_ = gxFifo_.front();
  gxFifo_.pop_front();
  commandActive_ = true;
  commandCyclesRemaining_ = commandCycles(
      activeCommand_.command, polygonAttribute_, static_cast<unsigned>(matrixMode_));
}
void NDS3DEngine::advanceCycles(uint32_t cycles) {
  while (!geometryLocked_ && !swapPending_) {
    if (!commandActive_) executeGxFifo();
    if (!commandActive_) return;
    if (cycles < commandCyclesRemaining_) {
      commandCyclesRemaining_ -= cycles;
      return;
    }
    cycles -= commandCyclesRemaining_;
    commandCyclesRemaining_ = 0u;
    const GxEntry completed = activeCommand_;
    commandActive_ = false;
    execute(completed);
    if (cycles == 0u) {
      executeGxFifo();
      return;
    }
  }
}
void NDS3DEngine::execute(const GxEntry& e) {
  const uint32_t p=e.parameter;
  switch(e.command) {
    case 0x10: matrixMode_=static_cast<MatrixMode>(p&3u); break;
    case 0x11: pushMatrix(); break;
    case 0x12: popMatrix(p); break;
    case 0x13: storeMatrix(p, false); break;
    case 0x14: storeMatrix(p, true); break;
    case 0x15: load(identity()); break;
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
      const std::size_t columns = count == 16u ? 4u : 3u;
      for (std::size_t i = 0u; i < count; ++i)
        matrix[(i % columns) * 4u + i / columns] = values[i];
      if (e.command == 0x16u || e.command == 0x17u)
        load(matrix);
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
      multiply(m, false); break; }
    case 0x1C: { Matrix m=identity(); m[3]=static_cast<int32_t>(p)/4096.0F;
      if(!gxFifo_.empty()&&gxFifo_.front().command==0x1C){m[7]=static_cast<int32_t>(gxFifo_.front().parameter)/4096.0F;gxFifo_.pop_front();}
      if(!gxFifo_.empty()&&gxFifo_.front().command==0x1C){m[11]=static_cast<int32_t>(gxFifo_.front().parameter)/4096.0F;gxFifo_.pop_front();}
      multiply(m); break; }
    case 0x20: { const unsigned r=p&31u,g=(p>>5u)&31u,b=(p>>10u)&31u;
      currentColor_=0xFF000000u|((r*255u/31u)<<16u)|((g*255u/31u)<<8u)|(b*255u/31u); break; }
    case 0x29: pendingAttribute_=p; break;
    case 0x21: {
      lastNormal_ = transformDirection(p);
      if ((textureParameter_ >> 30u) == 2u) {
        const Matrix& m = matrices_[static_cast<unsigned>(MatrixMode::Texture)];
        texcoordS_ = lastNormal_[0] * m[0] + lastNormal_[1] * m[4] +
                     lastNormal_[2] * m[8] + texcoordS_ * m[12];
        texcoordT_ = lastNormal_[0] * m[1] + lastNormal_[1] * m[5] +
                     lastNormal_[2] * m[9] + texcoordT_ * m[13];
      }
      shade(p);
      break;
    }
    case 0x30:  // DIF_AMB; bit 15 also sets the vertex color.
      diffuse_ = components(p);
      ambient_ = components(p >> 16u);
      if ((p & 0x8000u) != 0u)
        currentColor_ = rgb555(static_cast<uint16_t>(p), 255u);
      break;
    case 0x31:  // SPE_EMI
      specular_ = components(p);
      emission_ = components(p >> 16u);
      shininessTableEnabled_ = (p & 0x8000u) != 0u;
      break;
    case 0x32: lights_[p >> 30u].direction = transformDirection(p); break;
    case 0x33: lights_[p >> 30u].color = components(p); break;
    case 0x34: {  // SHININESS: 128 table bytes in 32 words.
      uint32_t word = p;
      for (std::size_t i = 0; i < 32u; ++i) {
        if (i != 0u) {
          word = gxFifo_.front().parameter;
          gxFifo_.pop_front();
        }
        for (std::size_t byte = 0; byte < 4u; ++byte)
          shininess_[i * 4u + byte] = static_cast<uint8_t>(word >> (byte * 8u));
      }
      break;
    }
    case 0x60: viewport_=p; break;
    case 0x70: {  // BOX_TEST: origin, width/height/depth extents.
      const uint32_t second = gxFifo_.front().parameter;
      gxFifo_.pop_front();
      const uint32_t third = gxFifo_.front().parameter;
      gxFifo_.pop_front();
      testBusy_ = true;
      boxTestResult_ = false;
      if (!primitiveOpen_) {
        const float x = signExtend(p & 0xFFFFu, 16u) / 4096.0F;
        const float y = signExtend(p >> 16u, 16u) / 4096.0F;
        const float z = signExtend(second & 0xFFFFu, 16u) / 4096.0F;
        const float width = signExtend(second >> 16u, 16u) / 4096.0F;
        const float height = signExtend(third & 0xFFFFu, 16u) / 4096.0F;
        const float depth = signExtend(third >> 16u, 16u) / 4096.0F;
        std::array<Vertex, 8> corners{};
        unsigned corner = 0u;
        for (unsigned iz = 0u; iz < 2u; ++iz)
          for (unsigned iy = 0u; iy < 2u; ++iy)
            for (unsigned ix = 0u; ix < 2u; ++ix)
              corners[corner++] = transform(objectVertex(
                  x + (ix ? width : 0.0F), y + (iy ? height : 0.0F),
                  z + (iz ? depth : 0.0F)));
        const auto distance = [](const Vertex& v, unsigned plane) {
          switch (plane) {
            case 0u: return v.x + v.w;
            case 1u: return v.w - v.x;
            case 2u: return v.y + v.w;
            case 3u: return v.w - v.y;
            case 4u: return v.z + v.w;
            default: return v.w - v.z;
          }
        };
        bool visible = true;
        for (unsigned plane = 0u; plane < 6u; ++plane) {
          bool anyInside = false;
          for (const Vertex& v : corners)
            anyInside = anyInside || distance(v, plane) >= 0.0F;
          if (!anyInside) { visible = false; break; }
        }
        boxTestResult_ = visible;
      }
      testBusy_ = false;
      break;
    }
    case 0x71: {  // POS_TEST also updates the inherited vertex coordinate.
      const uint32_t second = gxFifo_.front().parameter;
      gxFifo_.pop_front();
      const Vertex source = objectVertex(
          signExtend(p & 0xFFFFu, 16u) / 4096.0F,
          signExtend(p >> 16u, 16u) / 4096.0F,
          signExtend(second & 0xFFFFu, 16u) / 4096.0F);
      lastObjectVertex_ = source;
      testBusy_ = true;
      const Vertex result = transform(source);
      positionTestResult_ = {result.x, result.y, result.z, result.w};
      testBusy_ = false;
      break;
    }
    case 0x72:
      testBusy_ = true;
      lastNormal_ = transformDirection(p);
      vectorTestResult_ = lastNormal_;
      testBusy_ = false;
      break;
    case 0x22: {  // TEXCOORD: signed 12.4 texels.
      texcoordS_ = static_cast<float>(signExtend(p & 0xFFFFu, 16u)) / 16.0F;
      texcoordT_ = static_cast<float>(signExtend(p >> 16u, 16u)) / 16.0F;
      if ((textureParameter_ >> 30u) == 1u) {
        const Matrix& m = matrices_[static_cast<unsigned>(MatrixMode::Texture)];
        const float s = texcoordS_, t = texcoordT_;
        texcoordS_ = s * m[0] + t * m[4] + (m[8] + m[12]) / 16.0F;
        texcoordT_ = s * m[1] + t * m[5] + (m[9] + m[13]) / 16.0F;
      }
      break;
    }
    case 0x2A: textureParameter_ = p; break;
    case 0x2B: paletteBase_ = p & 0x1FFFu; break;
    case 0x50:
      if (primitiveOpen_) {
        geometryLocked_ = true;
      } else if (bus_ != nullptr && !swapPending_) {
        pendingPrimitives_.swap(primitives_);
        swapPending_ = true;
        swapFlags_ = p & 3u;
      }
      break;
    case 0x40: polygonAttribute_=pendingAttribute_; primitiveMode_=p&3u; primitiveOpen_=true; vertices_.clear(); break;
    case 0x41: primitiveOpen_=false; vertices_.clear(); break;
    case 0x23: { // VTX_16: signed 12.4 X/Y then signed 12.4 Z.
      const int32_t x=signExtend(p&0xFFFFu,16u);
      const int32_t y=signExtend(p>>16u,16u);
      int32_t z=0;
      if(!gxFifo_.empty()&&gxFifo_.front().command==0x23){z=signExtend(gxFifo_.front().parameter&0xFFFFu,16u);gxFifo_.pop_front();}
      appendVertex(objectVertex(x/4096.0F,y/4096.0F,z/4096.0F));
      break; }
    case 0x24: {
      const int32_t x = signExtend(p & 0x3FFu, 10u);
      const int32_t y = signExtend((p >> 10u) & 0x3FFu, 10u);
      const int32_t z = signExtend((p >> 20u) & 0x3FFu, 10u);
      appendVertex(objectVertex(x / 64.0F, y / 64.0F, z / 64.0F));
      break;
    }
    case 0x25: { // VTX_XY retains the previous object's Z coordinate.
      const int32_t x = signExtend(p & 0xFFFFu, 16u);
      const int32_t y = signExtend(p >> 16u, 16u);
      appendVertex(objectVertex(x / 4096.0F, y / 4096.0F, lastObjectVertex_.z));
      break;
    }
    case 0x26: { // VTX_XZ retains the previous object's Y coordinate.
      const int32_t x = signExtend(p & 0xFFFFu, 16u);
      const int32_t z = signExtend(p >> 16u, 16u);
      appendVertex(objectVertex(x / 4096.0F, lastObjectVertex_.y, z / 4096.0F));
      break;
    }
    case 0x27: { // VTX_YZ retains the previous object's X coordinate.
      const int32_t y = signExtend(p & 0xFFFFu, 16u);
      const int32_t z = signExtend(p >> 16u, 16u);
      appendVertex(objectVertex(lastObjectVertex_.x, y / 4096.0F, z / 4096.0F));
      break;
    }
    case 0x28: {
      lastObjectVertex_.x += signExtend(p & 0x3FFu, 10u) / 4096.0F;
      lastObjectVertex_.y += signExtend((p >> 10u) & 0x3FFu, 10u) / 4096.0F;
      lastObjectVertex_.z += signExtend((p >> 20u) & 0x3FFu, 10u) / 4096.0F;
      appendVertex(objectVertex(lastObjectVertex_.x, lastObjectVertex_.y,
                                lastObjectVertex_.z));
      break;
    }
    default: break;
  }
}
void NDS3DEngine::appendVertex(const Vertex& source) {
  lastObjectVertex_ = source;
  if (!primitiveOpen_) return;
  Vertex vertex = transform(source);
  vertex.color = currentColor_;
  vertex.s = texcoordS_;
  vertex.t = texcoordT_;
  // Mode 3 generates coordinates from the untransformed vertex position.
  if ((textureParameter_ >> 30u) == 3u) {
    const Matrix& m = matrices_[static_cast<unsigned>(MatrixMode::Texture)];
    vertex.s = source.x * m[0] + source.y * m[4] + source.z * m[8] + m[12];
    vertex.t = source.x * m[1] + source.y * m[5] + source.z * m[9] + m[13];
  }
  vertices_.push_back(vertex);
  if (primitiveMode_ == 0u && vertices_.size() >= 3u) {
    const std::size_t n = vertices_.size();
    addTriangle(vertices_[n - 3u], vertices_[n - 2u], vertices_[n - 1u]);
  } else if (primitiveMode_ == 1u && vertices_.size() >= 4u) {
    const std::size_t n = vertices_.size();
    addTriangle(vertices_[n - 4u], vertices_[n - 3u], vertices_[n - 2u]);
    addTriangle(vertices_[n - 4u], vertices_[n - 2u], vertices_[n - 1u]);
    vertices_.clear();
  } else if (primitiveMode_ == 2u && vertices_.size() >= 3u) {
    const std::size_t n = vertices_.size();
    if ((n & 1u) != 0u)
      addTriangle(vertices_[n - 3u], vertices_[n - 2u], vertices_[n - 1u]);
    else
      addTriangle(vertices_[n - 2u], vertices_[n - 3u], vertices_[n - 1u]);
  }
}
void NDS3DEngine::submitTriangle(const Vertex& a, const Vertex& b,
                                 const Vertex& c, uint32_t color) {
  Vertex flat[3] = {a, b, c};
  for (Vertex& vertex : flat) vertex.color = color;
  polygonAttribute_ = pendingAttribute_;
  addTriangle(flat[0], flat[1], flat[2]);
}
void NDS3DEngine::addTriangle(const Vertex& a, const Vertex& b,
                              const Vertex& c) {
  if (((polygonAttribute_ >> 16u) & 31u) == 0u) return;
  if (primitives_.size() >= kMaxTriangles) return;
  primitives_.push_back(
      {a, b, c, polygonAttribute_, textureParameter_, paletteBase_});
}
NDS3DEngine::Vector NDS3DEngine::transformDirection(uint32_t packed) const {
  // Three signed 10-bit components with 9 fractional bits.
  Vector input{};
  for (unsigned i = 0; i < 3u; ++i)
    input[i] = static_cast<float>(
                   signExtend((packed >> (i * 10u)) & 0x3FFu, 10u)) /
               512.0F;
  const Matrix& m = matrices_[2];
  Vector out{};
  for (unsigned row = 0; row < 3u; ++row)
    out[row] = m[row * 4u] * input[0] + m[row * 4u + 1u] * input[1] +
               m[row * 4u + 2u] * input[2];
  return out;
}
void NDS3DEngine::shade(uint32_t packedNormal) {
  const Vector normal = transformDirection(packedNormal);
  const auto dot = [&normal](const Vector& v) {
    return normal[0] * v[0] + normal[1] * v[1] + normal[2] * v[2];
  };
  Color result = emission_;
  for (unsigned i = 0; i < 4u; ++i) {
    if ((polygonAttribute_ & (1u << i)) == 0u) continue;
    const Light& light = lights_[i];
    const float diffuse = std::clamp(-dot(light.direction), 0.0F, 1.0F);
    // Specular approximation: cos(2a) of the half vector (view is -Z).
    Vector half{light.direction[0], light.direction[1],
                light.direction[2] - 1.0F};
    const float length = std::sqrt(half[0] * half[0] + half[1] * half[1] +
                                   half[2] * half[2]);
    float shine = 0.0F;
    if (length > 1e-6F) {
      const float cosine = std::clamp(-dot(half) / length, 0.0F, 1.0F);
      shine = std::max(0.0F, 2.0F * cosine * cosine - 1.0F);
    }
    if (shininessTableEnabled_)
      shine = static_cast<float>(
                  shininess_[static_cast<std::size_t>(shine * 127.0F)]) /
              255.0F;
    for (unsigned c = 0; c < 3u; ++c)
      result[c] += light.color[c] / 31.0F *
                   (specular_[c] * shine + diffuse_[c] * diffuse + ambient_[c]);
  }
  currentColor_ = 0xFF000000u;
  for (unsigned c = 0; c < 3u; ++c)
    currentColor_ |= static_cast<uint32_t>(
                         std::clamp(result[c], 0.0F, 31.0F) * 255.0F / 31.0F +
                         0.5F)
                     << (16u - c * 8u);
}
void NDS3DEngine::render() {
  executeGxFifo();
  if (bus_ != nullptr) return;
  advanceCycles(1000000u);
  drawPrimitives();
}

void NDS3DEngine::onVBlank() {
  if (!swapPending_ || bus_ == nullptr) return;
  swapPending_ = false;
  primitives_.swap(pendingPrimitives_);
  swapBuffers();
  executeGxFifo();
}

void NDS3DEngine::swapBuffers() {
  const uint32_t clear = bus_->read32(NDSBus::Cpu::Arm9, 0x04000350u);
  const uint16_t clearDepth =
      bus_->read16(NDSBus::Cpu::Arm9, 0x04000354u) & 0x7FFFu;
  framebuffer_.fill(rgb555(static_cast<uint16_t>(clear),
                           ((clear >> 16u) & 31u) * 255u / 31u));
  depth_.fill(static_cast<float>(clearDepth) / 32767.0F);
  polygonIds_.fill(static_cast<uint8_t>((clear >> 24u) & 0x3Fu));
  edgeCandidates_.fill(0u);
  fogFlags_.fill(static_cast<uint8_t>((clear >> 15u) & 1u));
  shadowMask_.fill(0u);
  drawPrimitives();
  if ((bus_->read16(NDSBus::Cpu::Arm9, 0x04000060u) & (1u << 5u)) != 0u)
    applyEdgeMarking();
}

bool NDS3DEngine::writePort(uint32_t address, uint32_t value) {
  if (address < 0x04000400u || address >= 0x04000600u) return false;
  if (address >= 0x04000440u) {
    const uint8_t command = static_cast<uint8_t>((address - 0x04000400u) >> 2u);
    while (!writeGxCommand(command, value)) {
      if (swapPending_ || geometryLocked_) break;
      advanceCycles(1u);
    }
  } else if (packedCommands_.empty()) {
    for (unsigned shift = 0; shift < 32u; shift += 8u) {
      const auto command = static_cast<uint8_t>(value >> shift);
      if (command != 0u) packedCommands_.push_back(command);
    }
    drainPackedCommands();
  } else {
    packedParameters_.push_back(value);
    drainPackedCommands();
  }
  executeGxFifo();
  return true;
}

void NDS3DEngine::drainPackedCommands() {
  while (!packedCommands_.empty()) {
    const uint8_t command = packedCommands_.front();
    const std::size_t count = parameterCount(command);
    if (packedParameters_.size() < count) return;
    if (count == 0u) {
      if (!writeGxCommand(command, 0u)) return;
    } else {
      for (std::size_t i = 0u; i < count; ++i) {
        while (!writeGxCommand(command, packedParameters_[i])) {
          if (swapPending_ || geometryLocked_) return;
          advanceCycles(1u);
        }
      }
      packedParameters_.erase(packedParameters_.begin(),
                              packedParameters_.begin() +
                                  static_cast<std::ptrdiff_t>(count));
    }
    packedCommands_.pop_front();
    executeGxFifo();
  }
}

uint32_t NDS3DEngine::sampleTexture(const Primitive& primitive, float s,
                                    float t) const {
  const uint32_t param = primitive.texture;
  const unsigned format = (param >> 26u) & 7u;
  const int width = 8 << ((param >> 20u) & 7u);
  const int height = 8 << ((param >> 23u) & 7u);
  // Repeat (optionally mirrored) or clamp one coordinate.
  const auto wrap = [](int value, int size, bool repeat, bool flip) {
    if (!repeat) return std::clamp(value, 0, size - 1);
    const int wrapped = value & (size - 1);
    return flip && (value & size) != 0 ? size - 1 - wrapped : wrapped;
  };
  const int u = wrap(static_cast<int>(std::floor(s)), width,
                     (param & (1u << 16u)) != 0u, (param & (1u << 18u)) != 0u);
  const int v = wrap(static_cast<int>(std::floor(t)), height,
                     (param & (1u << 17u)) != 0u, (param & (1u << 19u)) != 0u);
  const auto texel = static_cast<std::size_t>(v) *
                         static_cast<std::size_t>(width) +
                     static_cast<std::size_t>(u);
  const std::size_t base = (param & 0xFFFFu) * 8u;
  const auto textureByte = [this](std::size_t address) {
    return bus_->readTextureVramByte(static_cast<unsigned>(address >> 17u),
                                     address & 0x1FFFFu);
  };
  // 4-color palettes use 8-byte base units, every other format 16.
  const std::size_t palette =
      static_cast<std::size_t>(primitive.paletteBase) *
      (format == 2u ? 8u : 16u);
  const auto color = [this, palette](unsigned index, uint32_t alpha) {
    const std::size_t address = palette + index * 2u;
    const auto byte = [this](std::size_t where) {
      return bus_->readTexturePaletteByte(
          static_cast<unsigned>(where >> 14u), where & 0x3FFFu);
    };
    return rgb555(static_cast<uint16_t>(byte(address) |
                                        (byte(address + 1u) << 8u)),
                  alpha);
  };
  const bool transparentZero = (param & (1u << 29u)) != 0u;
  const auto indexed = [&](unsigned index) {
    return transparentZero && index == 0u ? 0u : color(index, 255u);
  };
  switch (format) {
    case 1u: {  // A3I5 hardware alpha expansion to five bits.
      const unsigned value = textureByte(base + texel);
      const unsigned alpha3 = value >> 5u;
      const unsigned alpha5 = alpha3 * 4u + alpha3 / 2u;
      return color(value & 31u, alpha5 * 255u / 31u);
    }
    case 2u:
      return indexed((textureByte(base + texel / 4u) >> ((texel & 3u) * 2u)) &
                     3u);
    case 3u:
      return indexed((textureByte(base + texel / 2u) >> ((texel & 1u) * 4u)) &
                     15u);
    case 4u:
      return indexed(textureByte(base + texel));
    case 6u: {  // A5I3
      const unsigned value = textureByte(base + texel);
      return color(value & 7u, (value >> 3u) * 255u / 31u);
    }
    case 7u: {  // Direct color; bit 15 is the alpha bit.
      const auto value = static_cast<uint16_t>(
          textureByte(base + texel * 2u) |
          (textureByte(base + texel * 2u + 1u) << 8u));
      return rgb555(value, (value & 0x8000u) != 0u ? 255u : 0u);
    }
    case 5u: {  // 4x4 compressed blocks, with per-block palette metadata.
      const std::size_t blocksPerRow = static_cast<std::size_t>(width / 4);
      const std::size_t block = static_cast<std::size_t>(v / 4) * blocksPerRow +
                                static_cast<std::size_t>(u / 4);
      const std::size_t blockAddress = base + block * 4u;
      const uint32_t texels = textureByte(blockAddress) |
          (static_cast<uint32_t>(textureByte(blockAddress + 1u)) << 8u) |
          (static_cast<uint32_t>(textureByte(blockAddress + 2u)) << 16u) |
          (static_cast<uint32_t>(textureByte(blockAddress + 3u)) << 24u);
      const unsigned local = static_cast<unsigned>(v & 3) * 4u +
                             static_cast<unsigned>(u & 3);
      const unsigned texelIndex = (texels >> (local * 2u)) & 3u;

      // The index stream for texture slot 0 is mirrored into slot 1 at
      // half the byte offset; slot 2 uses the upper 64 KiB of slot 1.
      const unsigned textureSlot = static_cast<unsigned>(blockAddress >> 17u);
      const std::size_t textureOffset = blockAddress & 0x1FFFFu;
      const std::size_t indexOffset =
          (textureSlot == 2u ? 0x10000u : 0u) + textureOffset / 2u;
      const uint16_t metadata = static_cast<uint16_t>(
          bus_->readTextureVramByte(1u, indexOffset) |
          (static_cast<uint16_t>(
               bus_->readTextureVramByte(1u, indexOffset + 1u)) << 8u));
      const unsigned mode = metadata >> 14u;
      const std::size_t paletteAddress =
          static_cast<std::size_t>(primitive.paletteBase) * 16u +
          static_cast<std::size_t>(metadata & 0x3FFFu) * 4u;
      const auto readPaletteColor = [&](std::size_t address) {
        return static_cast<uint16_t>(
            bus_->readTexturePaletteByte(
                static_cast<unsigned>(address >> 14u), address & 0x3FFFu) |
            (static_cast<uint16_t>(bus_->readTexturePaletteByte(
                 static_cast<unsigned>((address + 1u) >> 14u),
                 (address + 1u) & 0x3FFFu)) << 8u));
      };
      const uint16_t c0 = readPaletteColor(paletteAddress);
      const uint16_t c1 = readPaletteColor(paletteAddress + 2u);
      const auto interpolate = [](uint16_t a, uint16_t b, unsigned wa,
                                  unsigned wb, unsigned divisor) {
        const unsigned r = (((a & 31u) * wa) + ((b & 31u) * wb)) / divisor;
        const unsigned g = ((((a >> 5u) & 31u) * wa) +
                            (((b >> 5u) & 31u) * wb)) / divisor;
        const unsigned blue = ((((a >> 10u) & 31u) * wa) +
                               (((b >> 10u) & 31u) * wb)) / divisor;
        return static_cast<uint16_t>(r | (g << 5u) | (blue << 10u));
      };
      uint16_t selected = 0u;
      bool transparent = false;
      switch (texelIndex) {
        case 0u: selected = c0; break;
        case 1u: selected = c1; break;
        case 2u:
          if (mode == 0u || mode == 2u)
            selected = readPaletteColor(paletteAddress + 4u);
          else if (mode == 1u)
            selected = interpolate(c0, c1, 1u, 1u, 2u);
          else
            selected = interpolate(c0, c1, 5u, 3u, 8u);
          break;
        default:
          if (mode == 0u || mode == 1u) transparent = true;
          else if (mode == 2u) selected = readPaletteColor(paletteAddress + 6u);
          else selected = interpolate(c0, c1, 3u, 5u, 8u);
          break;
      }
      return transparent ? 0u : rgb555(selected, 255u);
    }
    default:
      return 0u;
  }
}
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
      case 4u: return v.z + v.w; // near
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
              previous.w + (current.w - previous.w) * t,
              previous.s + (current.s - previous.s) * t,
              previous.t + (current.t - previous.t) * t,
              lerpColor(previous.color, current.color, t)});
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
                      primitive.attribute, primitive.texture,
                      primitive.paletteBase});
  }
}

void NDS3DEngine::rasterizeClipped(const Primitive& p) {
  ScreenVertex a{}, b{}, c{};
  if (!project(p.a, viewport_, a) || !project(p.b, viewport_, b) ||
      !project(p.c, viewport_, c)) return;
  const float area = edge(a, b, c.x, c.y);
  if (std::abs(area) < 1e-6F) return;
  const unsigned culling = (p.attribute >> 6u) & 3u;
  const bool frontFacing = area < 0.0F;
  if ((culling == 1u && frontFacing) ||
      (culling == 2u && !frontFacing))
    return;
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
  // DISP3DCNT bit 0 enables texture mapping; format 0 means no texture.
  const bool textured =
      bus_ != nullptr && ((p.texture >> 26u) & 7u) != 0u &&
      (bus_->read16(NDSBus::Cpu::Arm9, 0x04000060u) & 1u) != 0u;
  const bool blending =
      bus_ != nullptr &&
      (bus_->read16(NDSBus::Cpu::Arm9, 0x04000060u) & 8u) != 0u;
  const uint32_t vertexAlpha = (((p.attribute >> 16u) & 31u) * 255u / 31u)
                               << 24u;
  const uint32_t displayControl = bus_ == nullptr ? 0u :
      bus_->read16(NDSBus::Cpu::Arm9, 0x04000060u);
  const bool antialias = (displayControl & (1u << 4u)) != 0u &&
                         ((p.attribute >> 16u) & 31u) == 31u;
  for (int y = minY; y <= maxY; ++y) {
    for (int x = minX; x <= maxX; ++x) {
      const float sx = static_cast<float>(x) + 0.5F;
      const float sy = static_cast<float>(y) + 0.5F;
      float wa = 0.0F, wb = 0.0F, wc = 0.0F;
      unsigned coverage = 0u;
      if (antialias) {
        constexpr std::array<float, 2> offsets{0.25F, 0.75F};
        for (const float oy : offsets) {
          for (const float ox : offsets) {
            const float sampleX = static_cast<float>(x) + ox;
            const float sampleY = static_cast<float>(y) + oy;
            const float sa = edge(b, c, sampleX, sampleY) / area;
            const float sb = edge(c, a, sampleX, sampleY) / area;
            const float sc = edge(a, b, sampleX, sampleY) / area;
            if (sa < 0.0F || sb < 0.0F || sc < 0.0F) continue;
            wa += sa; wb += sb; wc += sc; ++coverage;
          }
        }
        if (coverage == 0u) continue;
        const float invCoverage = 1.0F / static_cast<float>(coverage);
        wa *= invCoverage; wb *= invCoverage; wc *= invCoverage;
      } else {
        wa = edge(b, c, sx, sy) / area;
        wb = edge(c, a, sx, sy) / area;
        wc = edge(a, b, sx, sy) / area;
        if (wa < 0.0F || wb < 0.0F || wc < 0.0F) continue;
        coverage = 4u;
      }
      const float z = wa * a.z + wb * b.z + wc * c.z;
      const float wDepth = 1.0F /
          std::max(1.0e-8F, wa * a.iw + wb * b.iw + wc * c.iw);
      const float zDepth = std::clamp(z * 0.5F + 0.5F, 0.0F, 1.0F);
      const float normalizedWDepth = std::clamp(
          wDepth * 8.0F / 32767.0F, 0.0F, 1.0F);
      const float fragmentDepth =
          (swapFlags_ & 2u) != 0u ? normalizedWDepth : zDepth;
      const std::size_t index =
          static_cast<std::size_t>(y) * kWidth + static_cast<unsigned>(x);
      if (fragmentDepth >= depth_[index]) continue;
      const float iw = wa * a.iw + wb * b.iw + wc * c.iw;
      uint32_t color = 0;
      for (unsigned shift = 0; shift < 24u; shift += 8u) {
        const float value =
            (wa * a.iw * static_cast<float>((a.color >> shift) & 0xFFu) +
             wb * b.iw * static_cast<float>((b.color >> shift) & 0xFFu) +
             wc * c.iw * static_cast<float>((c.color >> shift) & 0xFFu)) /
            iw;
        color |= static_cast<uint32_t>(std::clamp(value + 0.5F, 0.0F, 255.0F))
                 << shift;
      }
      color |= vertexAlpha;
      const unsigned polygonMode = (p.attribute >> 4u) & 3u;
      uint32_t texel = 0xFFFFFFFFu;
      if (textured) {
        texel = sampleTexture(
            p, (wa * a.s + wb * b.s + wc * c.s) / iw,
            (wa * a.t + wb * b.t + wc * c.t) / iw);
        if (polygonMode == 0u) {
          color = modulate(texel, color);
        } else if (polygonMode == 1u) {
          const unsigned textureAlpha = texel >> 24u;
          for (unsigned shift = 0u; shift < 24u; shift += 8u) {
            const unsigned textureChannel = (texel >> shift) & 0xFFu;
            const unsigned vertexChannel = (color >> shift) & 0xFFu;
            const unsigned mixed = (textureChannel * textureAlpha +
                                    vertexChannel * (255u - textureAlpha)) / 255u;
            color = (color & ~(0xFFu << shift)) | (mixed << shift);
          }
          color = (color & 0x00FFFFFFu) | (vertexAlpha & 0xFF000000u);
        }
      }
      if (polygonMode == 2u) {
        const uint32_t displayControl =
            bus_ == nullptr ? 0u : bus_->read16(NDSBus::Cpu::Arm9, 0x04000060u);
        const unsigned toonIndex = (color >> 19u) & 31u;
        const uint16_t toon = bus_ == nullptr ? 0u :
            bus_->read16(NDSBus::Cpu::Arm9, 0x04000380u + toonIndex * 2u);
        uint32_t toonColor = rgb555(toon, 255u);
        if ((displayControl & (1u << 1u)) != 0u) {
          for (unsigned shift = 0u; shift < 24u; shift += 8u) {
            const unsigned sum = ((toonColor >> shift) & 0xFFu) +
                                 ((color >> shift) & 0xFFu);
            toonColor = (toonColor & ~(0xFFu << shift)) |
                        (std::min(255u, sum) << shift);
          }
        }
        color = (toonColor & 0x00FFFFFFu) | (vertexAlpha & 0xFF000000u);
      }
      bool shadowFragment = false;
      if (polygonMode == 3u) {
        const unsigned shadowId = (p.attribute >> 24u) & 63u;
        const unsigned alpha = (p.attribute >> 16u) & 31u;
        if (shadowId == 0u) {
          // Pass one writes the depth-qualified rear-face stencil mask only.
          if (alpha != 0u && alpha != 31u)
            shadowMask_[index] = 1u;
          continue;
        }
        // Pass two consumes the mask and only shades pixels outside it whose
        // receiver polygon ID differs. Alpha 1..30 is required by GX shadow
        // volumes; blending and fog then follow the ordinary pixel pipeline.
        const bool unmasked = shadowMask_[index] == 0u;
        const bool differentObject = polygonIds_[index] != shadowId;
        shadowMask_[index] = 0u;
        if (!unmasked || !differentObject || alpha == 0u || alpha == 31u)
          continue;
        shadowFragment = true;
      }
      if ((color >> 24u) == 0u) continue;
      if (antialias && coverage < 4u && (color >> 24u) == 255u) {
        const unsigned alpha = (coverage * 255u + 2u) / 4u;
        color = (color & 0x00FFFFFFu) | (alpha << 24u);
      }
      const unsigned alphaReference = bus_ == nullptr ? 0u :
          (bus_->read16(NDSBus::Cpu::Arm9, 0x04000340u) & 31u);
      const unsigned alpha5 = ((color >> 24u) * 31u) / 255u;
      if ((displayControl & (1u << 2u)) != 0u && alpha5 <= alphaReference)
        continue;
      const bool translucent = shadowFragment || (color >> 24u) < 255u;
      if (translucent && blending && (framebuffer_[index] >> 24u) != 0u)
        color = blend(color, framebuffer_[index]);

      const bool polygonFog = (p.attribute & (1u << 15u)) != 0u;
      const bool fogEnabled = shadowFragment
          ? (fogFlags_[index] != 0u && polygonFog)
          : translucent ? (fogFlags_[index] != 0u && polygonFog)
                        : polygonFog;
      fogFlags_[index] = static_cast<uint8_t>(
          shadowFragment || translucent
              ? (fogFlags_[index] && polygonFog) : polygonFog);
      if ((displayControl & (1u << 7u)) != 0u && fogEnabled) {
        const unsigned shift = (displayControl >> 8u) & 15u;
        const unsigned step = 0x400u >> shift;
        const unsigned depthValue = static_cast<unsigned>(
            std::clamp(fragmentDepth * 32767.0F, 0.0F, 32767.0F));
        const unsigned fogOffset =
            bus_->read16(NDSBus::Cpu::Arm9, 0x0400035Cu) & 0x7FFFu;
        float densityValue = 0.0F;
        if (step == 0u) {
          densityValue = depthValue <= fogOffset
              ? static_cast<float>(bus_->read8(NDSBus::Cpu::Arm9, 0x04000360u) & 0x7Fu)
              : static_cast<float>(bus_->read8(NDSBus::Cpu::Arm9, 0x0400037Fu) & 0x7Fu);
        } else {
          const float position =
              (static_cast<float>(depthValue) - static_cast<float>(fogOffset)) /
                  static_cast<float>(step) - 1.0F;
          if (position <= 0.0F) {
            densityValue = static_cast<float>(
                bus_->read8(NDSBus::Cpu::Arm9, 0x04000360u) & 0x7Fu);
          } else if (position >= 31.0F) {
            densityValue = static_cast<float>(
                bus_->read8(NDSBus::Cpu::Arm9, 0x0400037Fu) & 0x7Fu);
          } else {
            const unsigned lower = static_cast<unsigned>(std::floor(position));
            const float fraction = position - static_cast<float>(lower);
            const float aDensity = static_cast<float>(
                bus_->read8(NDSBus::Cpu::Arm9, 0x04000360u + lower) & 0x7Fu);
            const float bDensity = static_cast<float>(
                bus_->read8(NDSBus::Cpu::Arm9, 0x04000361u + lower) & 0x7Fu);
            densityValue = aDensity + (bDensity - aDensity) * fraction;
          }
        }
        const uint32_t fog = bus_->read32(NDSBus::Cpu::Arm9, 0x04000358u);
        unsigned factor = std::min(
            128u, static_cast<unsigned>(std::lround(densityValue)));
        if (factor == 127u) factor = 128u;
        if ((displayControl & (1u << 6u)) == 0u) {
          const uint32_t fogRgb = rgb555(static_cast<uint16_t>(fog), 255u);
          for (unsigned channelShift = 0u; channelShift < 24u; channelShift += 8u) {
            const unsigned source = (color >> channelShift) & 0xFFu;
            const unsigned target = (fogRgb >> channelShift) & 0xFFu;
            const unsigned mixed = (source * (128u - factor) +
                                    target * factor) / 128u;
            color = (color & ~(0xFFu << channelShift)) | (mixed << channelShift);
          }
        }
        const unsigned alpha = (color >> 24u) & 0xFFu;
        const unsigned fogA = ((fog >> 16u) & 31u) * 255u / 31u;
        const unsigned mixedAlpha = (alpha * (128u - factor) +
                                     fogA * factor) / 128u;
        color = (color & 0x00FFFFFFu) | (mixedAlpha << 24u);
      }
      if (!shadowFragment &&
          (!translucent || (p.attribute & (1u << 11u)) != 0u))
        depth_[index] = fragmentDepth;
      framebuffer_[index] = color;
      if (!shadowFragment && !translucent) {
        polygonIds_[index] = static_cast<uint8_t>((p.attribute >> 24u) & 0x3Fu);
        edgeCandidates_[index] = 1u;
      }
    }
  }
}

void NDS3DEngine::applyEdgeMarking() {
  const Frame source = framebuffer_;
  const auto ids = polygonIds_;
  const uint8_t rearId = static_cast<uint8_t>(
      (bus_->read32(NDSBus::Cpu::Arm9, 0x04000350u) >> 24u) & 63u);
  const float rearDepth = static_cast<float>(
      bus_->read16(NDSBus::Cpu::Arm9, 0x04000354u) & 0x7FFFu) / 32767.0F;
  for (unsigned y = 0u; y < kHeight; ++y) {
    for (unsigned x = 0u; x < kWidth; ++x) {
      const std::size_t index = static_cast<std::size_t>(y) * kWidth + x;
      if (edgeCandidates_[index] == 0u || (source[index] >> 24u) == 0u)
        continue;
      const uint8_t id = ids[index];
      const auto isFartherDifferent = [&](int nx, int ny) {
        if (nx < 0 || ny < 0 || nx >= static_cast<int>(kWidth) ||
            ny >= static_cast<int>(kHeight))
          return rearId != id && rearDepth > depth_[index];
        const std::size_t neighbour =
            static_cast<std::size_t>(ny) * kWidth + static_cast<unsigned>(nx);
        return ids[neighbour] != id && depth_[neighbour] > depth_[index];
      };
      const bool edgePixel =
          isFartherDifferent(static_cast<int>(x) - 1, static_cast<int>(y)) ||
          isFartherDifferent(static_cast<int>(x) + 1, static_cast<int>(y)) ||
          isFartherDifferent(static_cast<int>(x), static_cast<int>(y) - 1) ||
          isFartherDifferent(static_cast<int>(x), static_cast<int>(y) + 1);
      if (!edgePixel) continue;
      const unsigned edgeIndex = id >> 3u;
      const uint16_t edgeColor = bus_->read16(
          NDSBus::Cpu::Arm9, 0x04000330u + edgeIndex * 2u);
      framebuffer_[index] = rgb555(edgeColor, 255u);
    }
  }
}

void NDS3DEngine::drawPrimitives() {
  const auto opaque = [](const Primitive& p) {
    const unsigned format = (p.texture >> 26u) & 7u;
    const bool zeroIsTransparent =
        (p.texture & (1u << 29u)) != 0u &&
        format >= 2u && format <= 4u;
    return ((p.attribute >> 16u) & 31u) == 31u &&
           format != 1u && format != 5u && format != 6u && format != 7u &&
           !zeroIsTransparent;
  };
  auto split = std::stable_partition(primitives_.begin(), primitives_.end(), opaque);
  if ((swapFlags_ & 1u) == 0u) {
    std::stable_sort(split, primitives_.end(), [](const Primitive& a,
                                                  const Primitive& b) {
      const float za = (a.a.z / a.a.w + a.b.z / a.b.w + a.c.z / a.c.w) / 3.0F;
      const float zb = (b.a.z / b.a.w + b.b.z / b.b.w + b.c.z / b.c.w) / 3.0F;
      return za > zb;
    });
  }
  for (const auto& p : primitives_) rasterize(p);
  primitives_.clear();
}

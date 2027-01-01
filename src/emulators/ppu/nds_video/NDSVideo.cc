#include "emulators/ppu/nds_video/NDSVideo.hh"

#include "emulators/bus/nds_bus/NDSBus.hh"
#include "emulators/ppu/nds_video/NDS2DEngine.hh"

#include <algorithm>
#include <array>
#include <cstdint>

namespace {

uint16_t toRgb555(uint32_t color) {
  const unsigned red = (color >> 19u) & 0x1Fu;
  const unsigned green = (color >> 11u) & 0x1Fu;
  const unsigned blue = (color >> 3u) & 0x1Fu;
  return static_cast<uint16_t>(0x8000u | (red << 10u) | (green << 5u) |
                               blue);
}

uint16_t blendCapturePixels(uint32_t sourceA, uint16_t sourceB,
                            unsigned eva, unsigned evb) {
  const unsigned alphaA = (sourceA >> 24u) & 0xFFu;
  const unsigned alphaB = (sourceB & 0x8000u) != 0u ? 255u : 0u;
  const auto channel = [eva, evb, alphaA, alphaB](unsigned a, unsigned b) {
    const unsigned weighted =
        a * alphaA * eva / 255u + b * alphaB * evb / 255u;
    return std::min(31u, weighted / 16u);
  };
  const unsigned red = channel((sourceA >> 19u) & 0x1Fu,
                               (sourceB >> 10u) & 0x1Fu);
  const unsigned green = channel((sourceA >> 11u) & 0x1Fu,
                                 (sourceB >> 5u) & 0x1Fu);
  const unsigned blue = channel((sourceA >> 3u) & 0x1Fu, sourceB & 0x1Fu);
  const bool opaque = (alphaA != 0u && eva != 0u) ||
                      (alphaB != 0u && evb != 0u);
  return static_cast<uint16_t>((opaque ? 0x8000u : 0u) | (red << 10u) |
                               (green << 5u) | blue);
}

}  // namespace

NDSVideo::NDSVideo() : engineA_(false), engineB_(true) { engine3D_.reset(); }

void NDSVideo::reset() { engine3D_.reset(); }

void NDSVideo::renderFrame(const NDSBus& bus, Frame& output) {
  engine3D_.render();
  NDS2DEngine::Scanline lineA{};
  NDS2DEngine::Scanline lineB{};
  NDS3DEngine::Scanline line3D{};
  // POWCNT1 bit 15 sends engine A to the top screen; clear sends it below.
  const bool swapScreens =
      (bus.read16(NDSBus::Cpu::Arm9, 0x04000304u) & 0x8000u) == 0u;

  std::array<uint32_t, kWidth * kScreenHeight> captureA{};
  for (unsigned y = 0; y < kScreenHeight; ++y) {
    std::copy_n(engine3D_.framebuffer().begin() + y * kWidth, kWidth,
                line3D.begin());
    engineA_.renderScanline(bus, y, lineA, &line3D);
    engineB_.renderScanline(bus, y, lineB);
    std::copy(lineA.begin(), lineA.end(), captureA.begin() + y * kWidth);
    const auto& top = swapScreens ? lineB : lineA;
    const auto& bottom = swapScreens ? lineA : lineB;
    std::copy(top.begin(), top.end(), output.begin() + y * kWidth);
    std::copy(bottom.begin(), bottom.end(),
              output.begin() + (y + kScreenHeight) * kWidth);
  }

  // Display capture is a one-shot operation beginning at the next frame.
  // Only VRAM banks A-D mapped to LCDC are valid capture destinations.
  const uint32_t capture = bus.read32(NDSBus::Cpu::Arm9, 0x04000064u);
  if ((capture & (1u << 31u)) != 0u) {
    constexpr uint32_t kCaptureRegister = 0x04000064u;
    const unsigned size = (capture >> 20u) & 3u;
    const unsigned width = size == 0u ? 128u : 256u;
    const unsigned height =
        size == 0u ? 128u : (size == 1u ? 64u : (size == 2u ? 128u : 192u));
    const unsigned destinationBank = (capture >> 16u) & 3u;
    const unsigned destinationOffset = ((capture >> 18u) & 3u) * 0x8000u;
    const uint8_t destinationControl = bus.read8(
        NDSBus::Cpu::Arm9, 0x04000240u + destinationBank);
    if ((destinationControl & 0x87u) == 0x80u) {
      const unsigned sourceMode = (capture >> 29u) & 3u;
      const unsigned sourceBMode = (capture >> 25u) & 1u;
      const unsigned sourceBank = (bus.read16(
          NDSBus::Cpu::Arm9, 0x04000000u) >> 18u) & 3u;
      const unsigned sourceOffset = ((capture >> 26u) & 3u) * 0x8000u;
      const unsigned eva = std::min(16u, capture & 0x1Fu);
      const unsigned evb = std::min(16u, (capture >> 8u) & 0x1Fu);
      for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
          const std::size_t pixel = y * kWidth + x;
          const uint32_t sourceA =
              (capture & (1u << 24u)) != 0u
                  ? engine3D_.framebuffer()[pixel]
                  : captureA[pixel];
          uint16_t sourceB = 0u;
          if (sourceBMode == 0u) {
            const std::size_t sourceAddress =
                (sourceOffset + pixel * 2u) & 0x1FFFFu;
            sourceB = static_cast<uint16_t>(
                bus.readVramBankByte(sourceBank, sourceAddress) |
                (uint16_t{bus.readVramBankByte(sourceBank,
                                               (sourceAddress + 1u) & 0x1FFFFu)}
                 << 8u));
          }
          uint16_t result = 0u;
          if (sourceMode == 0u) {
            result = toRgb555(sourceA);
          } else if (sourceMode == 1u) {
            result = sourceB;
          } else {
            result = blendCapturePixels(sourceA, sourceB, eva, evb);
          }
          const std::size_t destinationAddress =
              (destinationOffset + pixel * 2u) & 0x1FFFFu;
          bus.writeVramBankByte(destinationBank, destinationAddress,
                                static_cast<uint8_t>(result));
          bus.writeVramBankByte(destinationBank,
                                (destinationAddress + 1u) & 0x1FFFFu,
                                static_cast<uint8_t>(result >> 8u));
        }
      }
    }
    bus.write32(NDSBus::Cpu::Arm9, kCaptureRegister,
                capture & ~(1u << 31u));
  }
}

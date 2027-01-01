#include "emulators/ppu/nds_video/NDSVideo.hh"

#include "emulators/bus/nds_bus/NDSBus.hh"
#include "emulators/ppu/nds_video/NDS2DEngine.hh"

#include <algorithm>

NDSVideo::NDSVideo() : engineA_(false), engineB_(true) {}

void NDSVideo::reset() {}

void NDSVideo::renderFrame(const NDSBus& bus, Frame& output) const {
  NDS2DEngine::Scanline lineA{};
  NDS2DEngine::Scanline lineB{};
  const bool swapScreens =
      (bus.read16(NDSBus::Cpu::Arm9, 0x04000304u) & 0x8000u) != 0u;

  for (unsigned y = 0; y < kScreenHeight; ++y) {
    engineA_.renderScanline(bus, y, lineA);
    engineB_.renderScanline(bus, y, lineB);
    const auto& top = swapScreens ? lineB : lineA;
    const auto& bottom = swapScreens ? lineA : lineB;
    std::copy(top.begin(), top.end(),
              output.begin() + y * kWidth);
    std::copy(bottom.begin(), bottom.end(),
              output.begin() + (y + kScreenHeight) * kWidth);
  }
}

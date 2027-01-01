#include "emulators/ppu/nds_video/NDSVideo.hh"

#include "emulators/bus/nds_bus/NDSBus.hh"
#include "emulators/ppu/nds_video/NDS2DEngine.hh"

#include <algorithm>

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

  for (unsigned y = 0; y < kScreenHeight; ++y) {
    std::copy_n(engine3D_.framebuffer().begin() + y * kWidth, kWidth,
                line3D.begin());
    engineA_.renderScanline(bus, y, lineA, &line3D);
    engineB_.renderScanline(bus, y, lineB);
    const auto& top = swapScreens ? lineB : lineA;
    const auto& bottom = swapScreens ? lineA : lineB;
    std::copy(top.begin(), top.end(),
              output.begin() + y * kWidth);
    std::copy(bottom.begin(), bottom.end(),
              output.begin() + (y + kScreenHeight) * kWidth);
  }
}

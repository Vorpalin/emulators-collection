#include <cstddef>
#include <cstdint>
#include <string>

#include "emulators/console/Console.hh"

namespace {

class SingleDisplayConsole final : public Console {
 public:
  bool loadProgram(const uint8_t*, std::size_t) override { return true; }
  void reset() override {}
  void stepFrame() override {}
  bool isHalted() const override { return false; }
  void setKey(int, bool) override {}
  int width() const override { return 160; }
  int height() const override { return 144; }
  const uint8_t* framebuffer() const override { return pixels_; }
  void setAudioSampleRate(int) override {}
  std::size_t audioFrameCount() const override { return 0; }
  const float* audioSamples() const override { return nullptr; }
  std::string saveState() const override { return {}; }
  bool loadState(const std::string&) override { return true; }

 private:
  uint8_t pixels_[160 * 144 * 4]{};
};

}  // namespace

int main() {
  SingleDisplayConsole console;

  // Legacy implementations automatically expose one primary RGBA display.
  if (console.displayCount() != 1) return 1;
  const DisplayInfo display = console.displayInfo(0);
  if (display.id != 0) return 2;
  if (display.width != 160) return 3;
  if (display.height != 144) return 4;
  if (display.strideBytes != 160U * 4U) return 5;
  if (display.role != DisplayRole::Primary) return 6;
  if (display.touchEnabled) return 7;
  if (console.displayFramebuffer(0) != console.framebuffer()) return 8;

  // Invalid display identifiers never alias the primary display.
  if (console.displayInfo(1).width != 0) return 9;
  if (console.displayInfo(1).height != 0) return 10;
  if (console.displayFramebuffer(1) != nullptr) return 11;

  // Pointer input is optional and safely ignored by legacy consoles.
  console.setPointer(0, 12, 34, true);
  console.setPointer(0, 12, 34, false);
}

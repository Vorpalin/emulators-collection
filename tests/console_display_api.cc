#include <cassert>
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
  assert(console.displayCount() == 1);
  const DisplayInfo display = console.displayInfo(0);
  assert(display.id == 0);
  assert(display.width == 160);
  assert(display.height == 144);
  assert(display.strideBytes == 160U * 4U);
  assert(display.role == DisplayRole::Primary);
  assert(!display.touchEnabled);
  assert(console.displayFramebuffer(0) == console.framebuffer());

  // Invalid display identifiers never alias the primary display.
  assert(console.displayInfo(1).width == 0);
  assert(console.displayInfo(1).height == 0);
  assert(console.displayFramebuffer(1) == nullptr);

  // Pointer input is optional and safely ignored by legacy consoles.
  console.setPointer(0, 12, 34, true);
  console.setPointer(0, 12, 34, false);
}

#include <cstddef>
#include <cstdint>
#include <string>

#include "emulators/console/Console.hh"

namespace {

class SingleDisplayConsole : public Console {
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

class MultiDisplayConsole final : public SingleDisplayConsole {
 public:
  std::size_t displayCount() const override { return 2; }
  DisplayInfo displayInfo(std::size_t id) const override {
    if (id == 0) return {0, 256, 192, 256U * 4U, DisplayRole::Primary, false};
    if (id == 1) return {1, 256, 192, 256U * 4U, DisplayRole::Secondary, true};
    return {};
  }
  const uint8_t* displayFramebuffer(std::size_t id) const override {
    if (id == 0) return top_;
    if (id == 1) return bottom_;
    return nullptr;
  }
  void setPointer(std::size_t id, int x, int y, bool pressed) override {
    lastDisplay_ = id;
    lastX_ = x;
    lastY_ = y;
    lastPressed_ = pressed;
  }

  std::size_t lastDisplay() const { return lastDisplay_; }
  int lastX() const { return lastX_; }
  int lastY() const { return lastY_; }
  bool lastPressed() const { return lastPressed_; }

 private:
  uint8_t top_[256 * 192 * 4]{};
  uint8_t bottom_[256 * 192 * 4]{};
  std::size_t lastDisplay_ = 0;
  int lastX_ = 0;
  int lastY_ = 0;
  bool lastPressed_ = false;
};

}  // namespace

int main() {
  SingleDisplayConsole legacy;

  // Legacy implementations automatically expose one primary RGBA display.
  if (legacy.displayCount() != 1) return 1;
  const DisplayInfo display = legacy.displayInfo(0);
  if (display.id != 0) return 2;
  if (display.width != 160) return 3;
  if (display.height != 144) return 4;
  if (display.strideBytes != 160U * 4U) return 5;
  if (display.role != DisplayRole::Primary) return 6;
  if (display.touchEnabled) return 7;
  if (legacy.displayFramebuffer(0) != legacy.framebuffer()) return 8;
  if (legacy.displayInfo(1).width != 0) return 9;
  if (legacy.displayInfo(1).height != 0) return 10;
  if (legacy.displayFramebuffer(1) != nullptr) return 11;

  // A multi-display implementation can expose independent buffers and touch.
  MultiDisplayConsole multi;
  if (multi.displayCount() != 2) return 12;
  const DisplayInfo primary = multi.displayInfo(0);
  const DisplayInfo secondary = multi.displayInfo(1);
  if (primary.id != 0 || primary.width != 256 || primary.height != 192) return 13;
  if (primary.strideBytes != 256U * 4U) return 14;
  if (primary.role != DisplayRole::Primary || primary.touchEnabled) return 15;
  if (secondary.id != 1 || secondary.width != 256 || secondary.height != 192) return 16;
  if (secondary.strideBytes != 256U * 4U) return 17;
  if (secondary.role != DisplayRole::Secondary || !secondary.touchEnabled) return 18;
  if (multi.displayFramebuffer(0) == multi.displayFramebuffer(1)) return 19;
  if (multi.displayFramebuffer(2) != nullptr) return 20;

  multi.setPointer(1, 120, 80, true);
  if (multi.lastDisplay() != 1 || multi.lastX() != 120 || multi.lastY() != 80 ||
      !multi.lastPressed()) {
    return 21;
  }
  multi.setPointer(1, 120, 80, false);
  if (multi.lastPressed()) return 22;
}

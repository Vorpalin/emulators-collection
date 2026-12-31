#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "emulators/bus/gba_bus/GBABus.hh"
#include "emulators/console/Console.hh"

/** First-party GBA machine integration. */
class GBAConsole final : public Console {
 public:
  static constexpr int kWidth = 240;
  static constexpr int kHeight = 160;
  enum Key : int { kA=0, kB=1, kSelect=2, kStart=3, kRight=4,
                   kLeft=5, kUp=6, kDown=7, kR=8, kL=9 };

  GBAConsole();
  bool loadProgram(const uint8_t* data, std::size_t size) override;
  void reset() override;
  void stepFrame() override;
  bool isHalted() const override { return halted_; }
  void setKey(int key, bool pressed) override;
  int width() const override { return kWidth; }
  int height() const override { return kHeight; }
  const uint8_t* framebuffer() const override { return framebuffer_.data(); }
  void setAudioSampleRate(int hz) override;
  std::size_t audioFrameCount() const override { return audio_.size()/2; }
  const float* audioSamples() const override { return audio_.data(); }
  std::string saveState() const override;
  bool loadState(const std::string& json) override;
  bool hasBattery() const override;
  std::vector<uint8_t> saveRam() const override;
  bool loadRam(const uint8_t* data, std::size_t size) override;
  bool consumeRamDirty() override;

 private:
  void tickPeripherals(unsigned cycles);
  void serviceInterrupt();
  void renderFrame();
  void buildWindowMask();
  void renderBitmapMode(unsigned mode);
  void renderBackgrounds(unsigned mode);
  void renderSprites();
  uint16_t applyColorEffects(uint16_t color, unsigned layer, std::size_t pixel, bool semiTransparent=false) const;
  void pushAudio();
  void runDma(unsigned channel, unsigned timing);
  void pushSoundFifo(unsigned fifo, uint32_t value, unsigned width);
  void clockSoundFifos(unsigned timer, uint32_t overflows);
  void mixDirectSound(float& left, float& right);
  static uint8_t expand5(uint16_t value);

  GBABus bus_;
  bool loaded_ = false;
  bool halted_ = false;
  int sampleRate_ = 48000;
  uint64_t frameCycles_ = 0;
  uint16_t keys_ = 0x03FF;
  std::array<uint8_t, kWidth*kHeight*4> framebuffer_{};
  std::array<uint8_t, kWidth*kHeight> pixelPriority_{};
  std::array<uint8_t, kWidth*kHeight> pixelWindow_{};
  std::array<uint16_t, kWidth*kHeight> pixelColor_{};
  std::array<uint8_t, kWidth*kHeight> pixelLayer_{};
  std::vector<float> audio_;
  std::array<uint16_t, 4> timerCounter_{};
  std::array<uint16_t, 4> timerReload_{};
  std::array<uint32_t, 4> timerPrescalerRemainder_{};
  std::array<bool, 4> timerEnabled_{};
  std::array<uint8_t, 4> dmaActive_{};
  std::array<uint32_t, 4> dmaSource_{};
  std::array<uint32_t, 4> dmaDest_{};
  std::array<uint32_t, 4> dmaCount_{};
  std::array<double, 2> squarePhase_{};
  std::array<std::array<int8_t, 32>, 2> soundFifo_{};
  std::array<unsigned, 2> soundFifoRead_{};
  std::array<unsigned, 2> soundFifoWrite_{};
  std::array<unsigned, 2> soundFifoCount_{};
  std::array<int8_t, 2> soundCurrentSample_{};
  std::array<bool, 2> soundDmaPending_{};
};

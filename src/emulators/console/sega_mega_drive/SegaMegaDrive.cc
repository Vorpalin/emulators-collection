#include "emulators/console/sega_mega_drive/SegaMegaDrive.hh"

#include <algorithm>
#include <iostream>

namespace {

// Expands a 5-bit channel to 8 bits.
inline uint8_t expand5(unsigned v) {
  return static_cast<uint8_t>((v << 3) | (v >> 2));
}

}  // namespace

SegaMegaDrive::SegaMegaDrive()
    : bus_(cart_, vdp_, psg_), cpu_(&bus_), z80_(&bus_.z80Bus()) {
  psg_.setSampleRate(sampleRate_);
  ym_.setSampleRate(sampleRate_);
  bus_.setFM(&ym_);
  vdp_.setDMAReader([this](uint32_t a) { return bus_.dmaRead(a); });
  vdp_.onFrameReady([this] { frameReady_ = true; });
  for (std::size_t i = 3; i < framebuffer_.size(); i += 4)
    framebuffer_[i] = 0xFF;
}

bool SegaMegaDrive::loadProgram(const uint8_t *data, std::size_t size) {
  loaded_ = cart_.load(data, size);
  if (!loaded_) {
    std::cerr << "Mega Drive: " << cart_.error() << std::endl;
    return false;
  }
  vdp_.setPAL(cart_.isPAL());
  psg_.setPAL(cart_.isPAL());
  ym_.setPAL(cart_.isPAL());
  reset();
  return true;
}

void SegaMegaDrive::reset() {
  if (!loaded_) return;
  cart_.reset();
  vdp_.reset();
  psg_.reset();
  ym_.reset();
  bus_.reset();
  bus_.consumeZ80ResetEdge();
  cpu_.reset();
  z80_.reset();
  z80Clocks_ = 0;
  z80Debt_ = 0;
  lastLevel_ = 0;
  frameReady_ = false;
  audio_.clear();
  renderFrame();
}

void SegaMegaDrive::setAudioSampleRate(int hz) {
  sampleRate_ = hz;
  psg_.setSampleRate(hz);
  ym_.setSampleRate(hz);
}

void SegaMegaDrive::setKey(int key, bool pressed) {
  static constexpr uint16_t kMap[12] = {
      MegaDriveBus::kRight, MegaDriveBus::kLeft,  MegaDriveBus::kUp,
      MegaDriveBus::kDown,  MegaDriveBus::kA,     MegaDriveBus::kB,
      MegaDriveBus::kC,     MegaDriveBus::kStart, MegaDriveBus::kX,
      MegaDriveBus::kY,     MegaDriveBus::kZ,     MegaDriveBus::kMode};
  if (key < 0 || key >= 12) return;
  if (key >= kX) bus_.setSixButton(0, true);
  const uint16_t bit = kMap[key];
  pad_ = pressed ? static_cast<uint16_t>(pad_ | bit)
                 : static_cast<uint16_t>(pad_ & ~bit);
  bus_.setPad(0, pad_);
}

uint32_t SegaMegaDrive::step() {
  const int level = vdp_.irqLevel();
  cpu_.setIRQLevel(level);
  const int mask = (cpu_.sr() >> 8) & 7;
  const bool willTake =
      level > 0 && (level > mask || (level == 7 && lastLevel_ != 7));
  lastLevel_ = level;
  uint32_t cycles = cpu_.execute();
  if (willTake) vdp_.acknowledgeInterrupt(level);
  cycles += vdp_.takeDmaStall();

  vdp_.tick(cycles);
  bus_.tick(cycles);
  ym_.step(cycles);

  // The Z80 and the PSG run at master / 15, the 68000 at master / 7.
  z80Clocks_ += static_cast<int>(cycles) * 7;
  const int z80Cycles = z80Clocks_ / 15;
  z80Clocks_ %= 15;
  psg_.step(static_cast<uint32_t>(z80Cycles));
  z80Debt_ += z80Cycles;
  if (bus_.consumeZ80ResetEdge()) {
    z80_.reset();
    z80Debt_ = 0;
  }
  while (z80Debt_ > 0) {
    if (!bus_.z80Running()) {
      z80Debt_ = 0;
      break;
    }
    z80_.setIRQ(vdp_.z80Irq());
    z80Debt_ -= static_cast<int>(z80_.execute());
  }
  return cycles;
}

void SegaMegaDrive::stepFrame() {
  audio_.clear();
  if (!loaded_) return;
  psg_.clearSamples();
  ym_.clearSamples();
  frameReady_ = false;
  // A frame is about 128,000 68000 cycles; the bound only protects against a
  // stuck VDP and never triggers in normal operation.
  for (int guard = 0; guard < 400000; ++guard) {
    step();
    if (frameReady_) break;
  }
  // Both chips produce interleaved stereo; the PSG fixes the frame count.
  audio_ = psg_.samples();
  const std::vector<float> &fm = ym_.samples();
  const std::size_t mixed = std::min(audio_.size(), fm.size());
  for (std::size_t i = 0; i < mixed; ++i)
    audio_[i] = std::clamp(audio_[i] + fm[i], -1.0f, 1.0f);
  renderFrame();
}

void SegaMegaDrive::renderFrame() {
  const auto &src = vdp_.framebuffer();
  const int w = vdp_.width();
  const int h = vdp_.height();
  std::size_t out = 0;
  for (int y = 0; y < h; ++y) {
    const std::size_t row = static_cast<std::size_t>(y) * kMaxWidth;
    for (int x = 0; x < w; ++x) {
      const uint16_t c = src[row + static_cast<std::size_t>(x)];
      framebuffer_[out++] = expand5(c & 0x1F);
      framebuffer_[out++] = expand5((c >> 5) & 0x1F);
      framebuffer_[out++] = expand5((c >> 10) & 0x1F);
      framebuffer_[out++] = 0xFF;
    }
  }
}

std::string SegaMegaDrive::saveState() const {
  SegaMegaDriveState s;
  s.cpu = cpu_.getState();
  s.z80 = z80_.getState();
  s.vdp = vdp_.getState();
  s.psg = psg_.getState();
  s.ym = ym_.getState();
  s.bus = bus_.getState();
  s.cart = cart_.getState();
  s.z80Clocks = z80Clocks_;
  s.z80Debt = z80Debt_;
  s.lastLevel = lastLevel_;
  const nlohmann::json j = s;
  return j.dump();
}

bool SegaMegaDrive::loadState(const std::string &json) {
  if (!loaded_) return false;
  try {
    const nlohmann::json j = nlohmann::json::parse(json);
    const auto s = j.get<SegaMegaDriveState>();
    cpu_.setState(s.cpu);
    z80_.setState(s.z80);
    vdp_.setState(s.vdp);
    psg_.setState(s.psg);
    ym_.setState(s.ym);
    bus_.setState(s.bus);
    cart_.setState(s.cart);
    z80Clocks_ = s.z80Clocks;
    z80Debt_ = s.z80Debt;
    lastLevel_ = s.lastLevel;
    frameReady_ = false;
    renderFrame();
    return true;
  } catch (const std::exception &e) {
    std::cerr << "Failed to parse JSON for loading state: " << e.what()
              << std::endl;
    return false;
  }
}

#pragma once
#include <cstdint>

#include "emulators/bus/gba_bus/GBABus.hh"
class GBAController {
 public:
  explicit GBAController(GBABus& bus) : bus_(bus) {}
  void reset() {
    keys_ = 0x03FF;
    bus_.setKeyInput(keys_);
  }
  void setKey(int key, bool pressed);
  uint16_t keys() const { return keys_; }
  void restoreKeys(uint16_t keys) {
    keys_ = static_cast<uint16_t>(keys & 0x03FFu);
    bus_.setKeyInput(keys_);
  }

 private:
  GBABus& bus_;
  uint16_t keys_ = 0x03FF;
};

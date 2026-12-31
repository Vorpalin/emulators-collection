#pragma once
#include <cstdint>
#include "emulators/bus/gba_bus/GBABus.hh"

/** GBA active-low ten-button keypad and KEYCNT interrupt logic. */
class GBAController {
 public:
  enum Key : int { kA=0,kB=1,kSelect=2,kStart=3,kRight=4,kLeft=5,kUp=6,kDown=7,kR=8,kL=9 };
  explicit GBAController(GBABus& bus):bus_(bus){}
  void reset(){keys_=0x03FF;bus_.setKeyInput(keys_);}
  void setKey(int key,bool pressed);
  uint16_t keys() const{return keys_;}
 private:
  GBABus& bus_;
  uint16_t keys_=0x03FF;
};

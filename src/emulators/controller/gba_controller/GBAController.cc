#include "emulators/controller/gba_controller/GBAController.hh"
void GBAController::setKey(int key, bool pressed) {
  if (key < 0 || key > 9) return;
  const uint16_t bit = static_cast<uint16_t>(1u << key);
  if (pressed)
    keys_ &= static_cast<uint16_t>(~bit);
  else
    keys_ |= bit;
  bus_.setKeyInput(keys_);
  const uint16_t control = bus_.io16(0x132u);
  const uint16_t selected = static_cast<uint16_t>(control & 0x03FFu);
  const uint16_t active = static_cast<uint16_t>((~keys_) & selected);
  const bool condition = (control & 0x8000u)
                             ? (selected != 0u && active == selected)
                             : (active != 0u);
  if ((control & 0x4000u) && condition) bus_.requestInterrupt(0x1000u);
}

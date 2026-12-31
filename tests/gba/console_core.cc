#include <array>
#include <cstdint>
#include <iostream>
#include <vector>

#include "emulators/console/game_boy_advance/GBAConsole.hh"

int main() {
  GBAConsole gba;
  std::vector<uint8_t> rom(0x10000, 0);
  // A tiny ARM branch-to-self keeps execution deterministic in this smoke test.
  rom[0] = 0xFE;
  rom[1] = 0xFF;
  rom[2] = 0xFF;
  rom[3] = 0xEA;
  const char saveMarker[] = "SRAM_V";
  for (std::size_t i = 0; i < sizeof(saveMarker) - 1; ++i)
    rom[0xC0 + i] = static_cast<uint8_t>(saveMarker[i]);
  if (!gba.loadProgram(rom.data(), rom.size())) return 1;
  if (gba.width() != 240 || gba.height() != 160 || gba.isHalted()) return 2;
  for (std::size_t i = 3; i < 240u * 160u * 4u; i += 4)
    if (gba.framebuffer()[i] != 0xFF) return 3;
  gba.setAudioSampleRate(44100);
  gba.setKey(GBAConsole::kA, true);
  gba.stepFrame();
  if (gba.isHalted() || gba.audioSamples() == nullptr) return 4;
  const std::string state = gba.saveState();
  if (state.empty()) return 5;
  gba.stepFrame();
  if (!gba.loadState(state)) return 6;
  const auto ram = gba.saveRam();
  if (ram.size() != 0x8000 || !gba.hasBattery()) return 7;
  if (!gba.loadRam(ram.data(), ram.size())) return 8;
  if (gba.loadRam(ram.data(), ram.size() - 1)) return 9;

  GBAConsole noSave;
  std::vector<uint8_t> plainRom(0x10000, 0);
  if (!noSave.loadProgram(plainRom.data(), plainRom.size())) return 10;
  if (noSave.hasBattery() || !noSave.saveRam().empty()) return 11;
  const auto emptySaveState = noSave.saveState();
  if (!noSave.loadState(emptySaveState)) return 12;
  return 0;
}

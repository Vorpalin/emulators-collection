// clang-format off
#include <memory>

#include "console_factory.hh"

int main() {
  constexpr const char* systems[] = {
      "chip8",
      "atari2600",
      "gameboy",
      "gba",
      "nds",
      "nes",
      "mastersystem",
      "gamegear",
      "megadrive",
  };

  for (const auto* system : systems) {
    std::unique_ptr<Console> console = createWasmConsole(system);
    if (!console) return 1;
  }

  if (createWasmConsole("") != nullptr) return 1;
  if (createWasmConsole("unknown") != nullptr) return 1;
  return 0;
}
// clang-format on

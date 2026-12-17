#include <cassert>
#include <memory>

#include "console_factory.hh"

int main() {
  constexpr const char* systems[] = {
      "chip8",
      "atari2600",
      "gameboy",
      "nes",
      "mastersystem",
      "gamegear",
      "megadrive",
  };

  for (const auto* system : systems) {
    std::unique_ptr<Console> console = createWasmConsole(system);
    assert(console != nullptr);
  }

  assert(createWasmConsole("") == nullptr);
  assert(createWasmConsole("unknown") == nullptr);
  return 0;
}

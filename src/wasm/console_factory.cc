// clang-format off
#include "console_factory.hh"

#include "emulators/console/atari2600/Atari2600.hh"
#include "emulators/console/chip8/Chip8.hh"
#include "emulators/console/game_boy/GameBoy.hh"
#include "emulators/console/game_boy_advance/GBAConsole.hh"
#include "emulators/console/game_gear/GameGear.hh"
#include "emulators/console/master_system/MasterSystem.hh"
#include "emulators/console/nes/Nes.hh"
#include "emulators/console/nds/NDSConsole.hh"
#include "emulators/console/sega_mega_drive/SegaMegaDrive.hh"

std::unique_ptr<Console> createWasmConsole(const std::string& system) {
  if (system == "chip8") return std::make_unique<Chip8>();
  if (system == "atari2600") return std::make_unique<Atari2600>();
  if (system == "gameboy") return std::make_unique<GameBoy>();
  if (system == "gba") return std::make_unique<GBAConsole>();
  if (system == "nes") return std::make_unique<Nes>();
  if (system == "nds") return std::make_unique<NDSConsole>();
  if (system == "mastersystem") return std::make_unique<MasterSystem>();
  if (system == "gamegear") return std::make_unique<GameGear>();
  if (system == "megadrive") return std::make_unique<SegaMegaDrive>();
  return nullptr;
}
// clang-format on

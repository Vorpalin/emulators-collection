# Tests

Native test runners exercise the emulator cores through CTest. Public test ROMs
are downloaded at pinned revisions by `fetch_roms.sh`; they are not stored in
the repository.

```sh
sh tests/fetch_roms.sh build-tests/test-roms
cmake -S . -B build-tests -G Ninja -DBUILD_TESTS=ON
cmake --build build-tests
ctest --test-dir build-tests -LE known-failure --output-on-failure
ctest --test-dir build-tests -L known-failure --output-on-failure
```

Set `-DTEST_ROMS_DIR=<dir>` to use another ROM directory. ROM-backed tests
whose files are missing are not registered. Synthetic hardware tests do not
need downloaded ROMs.

## Coverage by system

| System / component | Tests | Coverage |
| --- | --- | --- |
| CHIP-8 / Super-CHIP 48 | `chip8_rom_runner` | Timendus-style ROMs and deterministic framebuffer hashes. |
| Atari 2600 | `atari2600_core` | RIOT RAM, I/O direction, interval timer, TIA register/frame output, WSYNC and state round trips. |
| Game Boy / Game Boy Color | `gb_rom_runner`, `gb_frame_runner`, `gb_cpu_interrupts`, `gb_timer_accuracy`, `gb_ppu_accuracy`, `cgb_features` | CPU instruction ROMs, interrupt/HALT behaviour, timer edge/reload behaviour, PPU output, CGB banking, speed switch, HDMA and palettes. |
| NES | `nestest_cpu`, `nes_rom_runner`, `battery_roundtrip` | CPU instruction trace, Blargg ROMs, PPU register/OAM tests, MMC3 and battery RAM. |
| Master System / Game Gear | `z80_core`, `z80_cpm_runner`, `sega_vdp_core`, `sega_psg_core`, `master_system_bus_core`, `master_system_console_core` | Z80 instruction/timing exercisers, Mode 4 VDP, PSG, mappers, bus, controllers, frame output and save states. |
| Sega Mega Drive / Genesis | `m68000_sst`, `megadrive_vdp_core`, `megadrive_bus_core`, `megadrive_console_core`, `ym2612_core`, `sega_psg_core` | 68000 instruction tests, VDP ports/rendering/DMA/interrupts, cartridge formats and SSF2, bus arbitration, controller, audio and console save-state round trips. |

The Game Gear shares the Master System Z80, VDP and PSG implementations;
Game Gear-specific viewport, palette and stereo behaviour is exercised by
the shared component/console tests where applicable.

## Known failures and limitations

Tests labelled `known-failure` are registered but excluded from the fast CI
gate until the corresponding hardware behaviour is accurate enough. The
current labels are maintained in `RomTests.cmake`; that file is the source of
truth for the exact ROM list.

Current areas still needing work include:

- **Game Boy:** interrupt sequencing, HALT/interrupt edge cases, M-cycle memory
  timing and DMG APU behaviour.
- **NES:** dummy bus reads, MMC3 scanline IRQ timing, PPU vblank/NMI edges and
  APU frame/DMC timing. The current bus advances the PPU/APU after an entire
  CPU instruction, so accesses within one instruction are not yet interleaved
  with individual PPU dots.
- **Atari 2600:** synthetic component tests are a baseline; a curated
  compatibility-ROM suite and more detailed TIA/RIOT timing checks remain
  future work.
- **Game Gear / Master System:** expand machine-specific compatibility ROMs
  and validate PAL/NTSC edge cases.
- **Mega Drive:** expand commercial-homebrew compatibility coverage and
  additional 68000/VDP/YM2612 timing ROMs.

When a known-failure starts passing, remove its `KNOWN_FAILURE` flag from
`RomTests.cmake` so it becomes part of the CI regression gate.

## Adding a test

For a ROM-backed test, add a `rom_test(...)` entry to `RomTests.cmake` and
pin/download the ROM in `fetch_roms.sh`. For synthetic tests, add a small
runner under the relevant `tests/<system>/` directory, register it with
`add_executable` and `add_test` in `tests/CMakeLists.txt`, and keep the
test independent from copyrighted ROM data.

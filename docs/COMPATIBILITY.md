# System compatibility and ROM formats

This document describes the emulator systems currently registered by the web application and the cartridge formats implemented by the corresponding cores. A recognized filename extension only selects a core; it does not guarantee that every title, mapper, peripheral or regional variant is fully emulated.

## Supported systems

| System | Accepted extensions | Core / notable implementation scope |
| --- | --- | --- |
| CHIP-8 | .ch8 | CHIP-8 interpreter and configurable hexadecimal keypad. |
| Atari 2600 | .a26 | 6507, RIOT and TIA; 2 KiB and 4 KiB direct images plus 8 KiB F8 bank switching. |
| Game Boy / Game Boy Color | .gb, .gbc | LR35902, DMG/CGB video and cartridge support implemented by the Game Boy core. |
| Nintendo Entertainment System | .nes | iNES/NES cartridge path; implemented mapper set includes 0, 1, 2, 3, 4, 7 and 66. |
| Sega Master System | .sms | Z80, Sega VDP, PSG, Sega mapper and detected Codemasters mapper. |
| Sega Game Gear | .gg | Game Gear VDP viewport, palette and stereo PSG behavior through the Master System core. |
| Sega Mega Drive / Genesis | .md, .gen, .bin, .smd | 68000, Z80, VDP, YM2612, PSG, cartridge header parsing and SSF2 banking. |

## Image handling notes

- Master System and Game Gear images may include a 512-byte copier header. Partial final 16 KiB pages are padded by the cartridge loader.
- Mega Drive images support raw dumps and SMD interleaved images. A 512-byte copier header is recognized and removed where applicable. The cartridge loader currently caps images at 8 MiB.
- Atari 2600 images larger than 8 KiB are rejected by the current cartridge implementation. Other bank-switching schemes are not implied by the .a26 extension.
- NES support is mapper-dependent. The mapper list above reflects the implementations present in the source tree, not universal iNES compatibility.
- Game Boy cartridge compatibility depends on the mapper and hardware features implemented in the cartridge core; the extension alone does not identify those capabilities.

## Automated hardware coverage

The following native test targets provide deterministic coverage without shipping commercial ROMs:

| System | CTest targets | Covered behavior | Remaining gaps |
| --- | --- | --- | --- |
| Atari 2600 | `atari2600.core`, `atari2600.cartridge` | RIOT RAM/I/O/timer, TIA frame output and WSYNC, cartridge mirroring, F8 bank switching and state restoration. | Broader mapper coverage, cycle-level TIA/RIOT interactions and a curated homebrew compatibility suite. |
| Master System / Game Gear | `master_system.bus`, `sega.cartridge`, `sega_vdp.core`, `sega_psg.core` | CPU-visible memory map, Sega/Codemasters banking, ports, controller input, VDP rendering/interrupts, PSG tone/noise/stereo and save states. | PAL/NTSC timing, Game Gear LCD crop/palette/stereo edge cases and BIOS boot compatibility. |
| Mega Drive / Genesis | `megadrive.bus`, `megadrive.image_formats`, `megadrive.console`, `megadrive_vdp.core`, `ym2612.core`, `sega_psg.core` | 68000-driven console execution, cartridge formats and SSF2 banking, bus arbitration, VDP ports/rendering/DMA/interrupts, YM2612 and PSG register/audio behavior. | More 68000 timing ROMs, VDP edge cases, regional timing, Z80/FM synchronization and broader homebrew compatibility. |

A green synthetic test is evidence for the behavior listed in its row only. It is not a blanket compatibility claim for every title, mapper revision or regional hardware variant. When adding a new test, prefer a minimal synthetic fixture for a single hardware invariant; use freely redistributable homebrew ROMs for end-to-end behavior and record the exact revision and expected result.


## Local data and privacy

ROM files and battery-backed saves are stored in the browser's local IndexedDB. They are not uploaded to the account service. Clearing browser site data or moving to another browser/device can remove access to locally stored ROMs and saves, so users should keep their own legally obtained source files and save backups.

## Validation

The repository contains synthetic component, cartridge and console tests that do not require copyrighted game ROMs. Optional compatibility ROM suites are fetched by the test scripts when configured; a passing synthetic test suite is not a claim that every commercial game is compatible.

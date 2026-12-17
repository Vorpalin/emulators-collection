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

## Local data and privacy

ROM files and battery-backed saves are stored in the browser's local IndexedDB. They are not uploaded to the account service. Clearing browser site data or moving to another browser/device can remove access to locally stored ROMs and saves, so users should keep their own legally obtained source files and save backups.

## Validation

The repository contains synthetic component, cartridge and console tests that do not require copyrighted game ROMs. Optional compatibility ROM suites are fetched by the test scripts when configured; a passing synthetic test suite is not a claim that every commercial game is compatible.

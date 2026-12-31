# Game Boy Advance implementation

## Scope

Add a native, platform-independent Game Boy Advance emulator that implements
the existing `Console` contract and can later be compiled to WebAssembly.
The target is the original Game Boy Advance.

The GBA uses an ARM7TDMI core (ARMv4T with ARM and Thumb instruction sets),
a 240x160 display, memory regions with distinct access timings, DMA, timers,
interrupts, cartridge save devices and a multi-channel audio unit.

## Implementation milestones

### Phase 1 — ARM7TDMI foundation

- [x] Define the visible register file and CPSR mode/flag representation.
- [x] Implement mode-dependent banked registers, SPSRs and exception entry/return.
- [x] Implement ARM data processing, barrel shifter, multiply/long multiply, SWP,
      branches, single/halfword transfers, block transfers, PSR transfers and SWI.
- [x] Implement the documented Thumb instruction groups and fetch/execute entry point.
- [x] Implement privileged user-bank LDM/STM transfers and native halfword fetch/store callbacks.
- [x] Correct Thumb IRQ/FIQ exception return-address calculation.
- [x] Expose complete banked CPU snapshots for save states.
- [x] Add a first bus wait-state model for BIOS, EWRAM, IWRAM, Game Pak and SRAM.
- [x] Add basic pipeline refill cycle accounting for control-flow changes.
- [x] Account for ARM/Thumb multiply internal cycles based on multiplier width.
- [ ] Validate every ARMv4T/Thumb corner case against an architectural conformance suite.
- [ ] Replace the current instruction-level timing estimate with complete ARM7TDMI
      pipeline, prefetch-buffer, internal-cycle and interrupt-sampling accuracy.
- [ ] Implement precise unaligned access and region-specific sequential/non-sequential
      behavior for every instruction and transfer sequence.

### Phase 2 — GBA system bus and memory

- [x] Add a platform-independent GBA bus and attach the ARM7TDMI memory callbacks.
- [x] Implement the 16 KiB BIOS window, BIOS-only visibility and BIOS data latch.
- [x] Implement mirrored EWRAM/IWRAM, palette RAM, VRAM and OAM.
- [x] Implement byte, halfword and word access paths, including video-memory rules.
- [x] Map cartridge ROM and implement SRAM, Flash 64 KiB/128 KiB and EEPROM devices.
- [x] Add I/O behavior for KEYINPUT, IF write-one-to-clear and interrupt requests.
- [x] Add initial region-based access wait-state accounting.
- [x] Add WAITCNT-controlled first/sequential Game Pak wait states.
- [x] Account for halfword reads in the open-bus latch and native halfword CPU transactions.
- [ ] Complete hardware-accurate open-bus behavior, Game Pak prefetch and
      exact DMA/bus arbitration.
- [x] Infer EEPROM capacity from the cartridge's serial DMA transfer length (9/73
      halfwords for 512 bytes, 17/81 for 8 KiB) instead of ROM-size heuristics.
- [ ] Validate all save-device command variants against commercial/homebrew EEPROM
      test cases, including interrupted and repeated DMA transactions.

The ROM is supplied by the host; no copyrighted image is bundled. A native host
may load a real BIOS. Without one (the web build), `GBABios` installs a minimal
IRQ dispatcher and reimplements the common SWI calls (halt and interrupt waits,
division, square root, arctangent, memory copies, affine setup, bit/LZ77/RL
decompression). Huffman and 8-/16-bit differential unfilters are implemented in the HLE. The BIOS sound-driver initialization/mode/VSync/channel-clear entrypoints and MIDI pitch helper are implemented; the software PCM voice mixer and MusicPlayer SWIs are not yet implemented.

### Phase 3 — Peripherals

- [x] Implement the keypad register, active-low button state and keypad IRQ request.
- [x] Implement basic timer counters, prescalers, cascade overflow and timer IRQs.
- [x] Implement immediate DMA and basic HBlank/VBlank-triggered DMA transfers.
- [x] Implement scanline/VBlank/HBlank status and corresponding IRQ events.
- [x] Implement bitmap display modes 3, 4 and 5.
- [x] Implement text BG0-BG3 rendering (4bpp/8bpp, screen blocks, scroll and flips).
- [x] Implement affine BG2/BG3 rendering for modes 1 and 2, including matrix/reference
      registers, overflow/wrap and mosaic sampling.
- [x] Implement non-affine tiled OBJ rendering with 4bpp/8bpp palettes and flips.
- [x] Implement BG layer priority composition and BG mosaic sampling.
- [x] Implement WIN0/WIN1/outside window masks and affine/double-size OBJ transforms.
- [x] Implement tiled OBJ-window masking for affine and non-affine sprites.
- [x] Implement semi-transparent OBJ behavior and BG/OBJ color-effect blending
      for alpha, brighten and darken modes.
- [x] Apply BG2 enable/window masks and color effects to bitmap modes 3-5.
- [x] Implement OBJ mosaic sampling for affine and non-affine sprites.
- [ ] Implement exact HBlank/VBlank DMA scheduling, DMA repeat/FIFO special modes,
      bus arbitration and channel priority.
- [x] Implement initial PSG square-channel oscillators, duty cycles, stereo routing
      and persistent sample phases.
- [x] Add PSG square-channel volume envelopes and length counters, channel 1 sweep,
      wave RAM playback and the noise LFSR channel.
- [ ] Validate PSG trigger/length/envelope edge cases, wave-bank access and noise
      polynomial timing against hardware test ROMs; add hardware-accurate resampling.
- [x] Preserve PSG oscillator, envelope, sweep, length and sequencer state in save states.
- [x] Implement BIOS SoundBiasChange, MidiKey2Freq, SoundDriverInit work-area setup,
      SoundDriverMode register/configuration handling, SoundDriverVSync FIFO DMA setup
      and SoundChannelClear.
- [ ] Implement SoundDriverMain PCM voice mixing, MusicPlayerOpen/Start/Stop/Continue/
      FadeOut and VSyncOn/Off state semantics; validate the SoundArea ABI against BIOS
      hardware traces. Direct Sound FIFO/timer/DMA plumbing still needs validation.
- [x] Render the visible framebuffer incrementally, one scanline at each line boundary.
- [ ] Replace instruction-boundary scanline updates with dot/pixel-accurate PPU timing,
      including mid-scanline register effects and exact HBlank/VBlank edge scheduling.
- [ ] Validate PPU timing and peripheral register edge cases against public test ROMs.

The renderer now composes visible output one scanline at a time. The CPU still advances in instruction-sized steps and peripheral time is reconciled after each instruction; dot-accurate PPU timing and mid-scanline register effects are not implemented. PSG channel coverage has been expanded, but full BIOS sound-driver compatibility and hardware-accurate channel timing remain outstanding.

### Phase 4 — Console integration

- [x] Add `GBAConsole : Console` with a 240x160 RGBA framebuffer.
- [x] Add frame stepping driven by CPU bus access cycles and an audio output buffer.
- [x] Add ROM marker-based save-device selection for SRAM, Flash and EEPROM.
- [x] Expose battery RAM load/save and dirty tracking through the Console interface.
- [x] Add versioned save states for CPU banks, work/video memory, I/O, timers, DMA,
      keypad, audio oscillator phases and battery RAM.
- [x] Register `gba` in the WASM factory and the web system registry (.gba/.agb).
- [x] Add synthetic native console and factory tests.
- [ ] Validate real homebrew/public test ROMs from reset through video/audio output.
- [ ] Validate long-running frame pacing, save-state compatibility and browser gameplay
      under Emscripten; commercial-game compatibility is not claimed.

## Test ROM results

Run headless against [jsmolka/gba-tests](https://github.com/jsmolka/gba-tests)
without a BIOS image (31 December 2026):

| ROM | Result |
| --- | --- |
| `arm`, `thumb`, `memory`, `bios`, `unsafe` | pass |
| `save/none`, `save/sram`, `save/flash64`, `save/flash128` | pass |
| `ppu/hello`, `ppu/shades`, `ppu/stripes` | render (visual check) |
| `nes` | fails test 1: the two-instruction prefetch is not emulated |

## Accuracy and testing policy

Each milestone must include deterministic native tests. CPU instruction tests
must validate result registers, CPSR flags, PC behaviour and cycle counts. The CPU can fetch and execute supplied ARM/Thumb opcodes through injected memory
callbacks. ARM coverage includes data processing, multiply/long multiply, SWP, branches, single and
halfword transfers, block transfers, PSR transfers and SWI. Thumb coverage includes
ALU, high-register operations/BX, immediate/register transfers, signed/halfword
transfers, literal loads, SP-relative operations, PUSH/POP, LDM/STM and branches.
The implementation is still not cycle-accurate: bus wait states, pipeline refill
costs, interrupt sampling, a complete ARMv4T conformance suite and hardware quirks
remain to be validated. Privileged user-bank LDM/STM transfers are implemented and covered by focused unit tests.

Peripheral tests must validate register side effects and timing. Commercial-game
compatibility must not be advertised until CPU, bus, PPU, audio and cartridge
paths are integrated and validated together.

This initial CPU foundation is not yet a bootable GBA emulator.

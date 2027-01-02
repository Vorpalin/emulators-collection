# Nintendo DS implementation

The Nintendo DS target is an integrated emulator milestone. The eventual feature PR
must include both processors, memory and peripheral systems, 2D/3D graphics, audio,
input, cartridge/save handling, save states, and native/WebAssembly integration.
This document tracks implementation boundaries and deliberately distinguishes
implemented behaviour from planned hardware.

## Core boundaries

- `NDSConsole`: owns the machine, schedules both CPUs and peripherals, and
  implements the platform-neutral `Console` interface.
- `NDSBus`: CPU-specific memory access and memory-region decoding.
- `ARM946ES`: ARM9 execution, CP15, TCM/cache controls, exceptions and timing.
- `ARM7TDMI`: reuse the existing ARM7TDMI core only after validating DS-specific
  reset, exception, bus and timing behaviour.
- `NDSInterruptController`, `NDSTimer`, `NDSDMA`, `NDSIPC`: memory-mapped
  system peripherals and CPU event signalling.
- `NDSScheduler`: deterministic instruction-boundary scheduling using the
  ARM9:ARM7 2:1 clock ratio and shared peripheral time advancement.
- `NDSVideo`: two 2D engines, 3D geometry/rasterization, VRAM mapping and
  display composition.
- `NDSAudio`: channel playback, capture, mixing and host sample conversion.
- `NDSCartridge`: NDS header validation, ROM/command interface and save devices.

## Implementation status

This branch starts with a deliberately small, testable memory-bus slice:

- [x] Main RAM backing store and shared visibility for ARM9/ARM7.
- [x] Initial shared-WRAM and ARM7-private-WRAM windows.
- [x] Basic I/O register backing storage.
- [x] Little-endian byte/halfword/word access and native unit tests.
- [x] Initial WRAMCNT ownership modes and CPU-specific shared-WRAM access (needs hardware-test validation).
- [x] Separate user-provided ARM9 (32 KiB) and ARM7 (16 KiB) BIOS images, exact-size validation, CPU-specific read-only mappings, reset persistence, console-level BIOS loading, and a BIOS-vector startup path when both images are present (secure boot flow, BIOS service execution, firmware hand-off and HLE fallback remain outstanding).
- [x] Physical VRAM A-I bank storage and initial ARM9 LCDC, engine-A BG/OBJ, engine-B BG/OBJ and ARM7 C/D VRAM windows, including bank enable/mode/offset selection and VRAMSTAT ownership reporting (synthetic bus tests; overlap and hardware timing validation outstanding).
- [x] Graphics-side VRAM accessors for 3D texture and texture-palette banks plus A/B extended BG/OBJ palette mappings; the 2D renderer consumes extended BG palettes for 8bpp tiled backgrounds when DISPCNT bit 30 is enabled, with BG0/BG1 alternate slot selection through BGxCNT bit 13; extended OBJ palettes are consumed for 8bpp sprites when DISPCNT bit 31 is enabled. Engine-A BG and OBJ framebuffer regressions cover the paths.
- [x] ARM9 palette RAM and OAM backing stores, with halfword OAM writes and ignored OAM byte writes (synthetic bus tests).
- [ ] Hardware-accurate VRAM overlap/priority, ARM7 VRAMSTAT semantics, palette/OAM restrictions and bus timing; renderer integration for all mapped BG/OBJ/texture/extended-palette regions.
- [x] User-supplied slot-1 ROM image storage and initial read-only 32 MiB ROM window visible to ARM9/ARM7, with little-endian reads and out-of-image open-bus value (synthetic bus tests; this is only a direct ROM-window slice, not the DS game-card command/KEY1 protocol).
- [ ] Hardware-accurate game-card command/FIFO protocol, KEY1/KEY2 secure-area handling, ROMCTRL timing, and save-memory devices. A first-pass ARM9 0xB7 READ DATA command now transfers the selected ROM range through CARD_DATA with synthesized ready/busy status, a 0x200-byte block test and a data-ready callback wired to Game Card DMA; FIFO timing, transfer pacing, other commands and encryption remain outstanding.
- [x] Initial ARM946E-S CP15 ID/cache-type/TCM-size registers, control and ITCM/DTCM region model with physical TCM storage and aliasing (unit-tested; partial CP15 coverage).
- [x] ARM9 memory-access path routes data accesses through ITCM/DTCM overlays and instruction fetches through ITCM before the DS bus; ITCM/DTCM load modes redirect reads to external memory/cache while writes continue to initialize the selected TCM (integration-tested).
- [x] Privileged ARM MRC/MCR p15 transfer decoding for modeled CP15 registers, including MRC-to-R15 NZCV flag transfer (unit-tested and dispatched by the initial ARM9 execution core).
- [x] Initial ARM9 architectural state with User/System, FIQ, IRQ, Supervisor, Abort and Undefined register banks, SPSRs, CPSR mode validation and exception-entry vectors (unit-tested; no instruction execution yet).
- [x] Initial ARM9 ARM-state execution slice: condition evaluation, data-processing operations, immediate/register operand shifts, B/BL, BX, privileged CP15 MRC/MCR, word/byte and halfword/signed LDR/STR transfers with pre/post indexing and writeback (native tests; not a complete ARM946E-S core).
- [x] ARM9 core fetch/load-store callback integration with `NDSARM9Memory`, including ITCM instruction fetch and CP15 TCM overlays (integration-tested).
- [x] Initial ARM-state LDM/STM increment/decrement addressing modes with register-list ordering and writeback (native synthetic tests; user-bank/exception-return variants remain unsupported).
- [x] Initial ARM-state MRS/MSR CPSR/SPSR transfers with field masks, immediate/register operands, privileged control writes and User-mode flag-only CPSR writes (synthetic tests; full ARM946E-S validation remains outstanding).
- [x] ARMv5TE PLD (immediate and register-offset encodings) accepted as an architecturally inert preload hint; no memory access or exception is generated when the optional preload optimization is not modeled.
- [x] ARM-state MUL/MLA, long multiply, all ARMv5TE DSP multiply families (SMULxy, SMLAxy, SMLALxy, SMULWy, SMLAWy), LDRD/STRD, CLZ, BKPT-to-Prefetch-Abort and saturating Q arithmetic (synthetic instruction-level tests; hardware validation and cycle timing remain outstanding).
- [x] Initial ARM-state SWP/SWPB read-modify-write exchange instructions with aligned word and byte-lane handling (synthetic tests; bus-level atomicity and hardware timing still require validation).
- [x] ARM9 Thumb execution path with 16-bit fetch, ALU, memory transfers, stack operations, branches, BL/BLX, SWI, BX and ARMv5T PC-load interworking for POP {pc} (synthetic tests; timing and compatibility validation remain outstanding).
- [x] ARM9 IRQ/FIQ line sampling at instruction boundaries, banked exception entry and connection to the CPU-local interrupt controller (synthetic tests; exception-return corner cases and priority/timing accuracy remain outstanding).
- [x] ARM9 `LDM^`/`STM^` User-bank transfers and `LDM^` exception return (SPSR-to-CPSR restore, ARM/Thumb PC alignment), with synthetic regressions for User r13/r14 banking and return to Thumb.
- [x] ARM9 Undefined Instruction entry now uses the configured high-vector base and records the correct ARM/Thumb return address; FIQ entry also honors the configured vector base (synthetic high-vector tests).
- [x] ARMv5TE signed halfword multiply subset: SMULxy and SMLAxy, including signed halfword selection, accumulator addition and sticky CPSR.Q on signed overflow (synthetic tests; SMLAWy/SMULWy/SMLALxy and hardware timing remain outstanding).
- [x] ARM946E-S MPU region descriptors (8 regions), independent standard and extended instruction/data access permissions (including read-only modes), region priority and user/privileged read/write checks; memory violations now enter Prefetch Abort or Data Abort (synthetic integration tests). Cache-line fills validate MPU permissions across the complete 32-byte line, while cache hits still validate each requested byte. Dedicated CP15 regressions now also cover 4 KiB region boundaries, privileged-only AP=01, user-read-only AP=10, independent instruction/data permissions and region-7 overlap priority.
- [x] ARM946E-S abort entry vectors and architectural LR offsets, `SUBS pc,lr,#8/#4` exception returns, precise fault-address/access diagnostics, and base-restored Data Abort handling when ARM or Thumb LDM has already loaded its base register; ARMv5T BLX and LDR/LDM/POP-to-PC interworking (synthetic integration tests).
- [x] ARM946E-S cache attributes and functional 4-way set-associative caches (4 KiB D-cache / 8 KiB I-cache, 32-byte lines), D-cache allocate-on-read-miss, write-through/write-back modes, 16-byte dirty-half tracking, 16-entry address/data write-buffer FIFO, c7 invalidate/clean/clean+invalidate/prefetch/drain and index/segment operations, c9 segment lockdown, c1 bit-14 round-robin selection, deterministic pseudo-random replacement, cache reset and c7 WFI (write-buffer drain plus IRQ/FIQ wake); synthetic cache-coherency, replacement, write-buffer and lockdown regressions. Exact pseudo-random sequence, bus burst timing, write-buffer slot arbitration and EDBGREQ/debug wake remain unmodeled. ARM946E-S does not expose separate DFSR/IFSR/FAR CP15 registers; the core instead retains the faulting address and access class in debugger-facing abort diagnostics.
- [x] ARM7TDMI core connected to the DS bus with IRQ wiring, ARM/Thumb execution, banked exception state, User-bank block transfers, SPSR-restoring `LDM^` and explicit Data/Prefetch Abort entry APIs, reserved ARM/Thumb Undefined traps and User-mode SPSR privilege traps (synthetic tests).
- [x] ARM7TDMI audit fixes: reject prohibited MUL/long-multiply register aliases, correct signed versus unsigned long-multiply early termination and long-result cycle counts, prevent MSR from changing CPSR.T, reject odd-address halfword transfers deterministically, enforce post-index PC-base/register-offset restrictions, and correct STRH PC's instruction+12 value. Added ARM/Thumb IRQ-return, multiply-timing and halfword-alignment regressions. Typed bus aborts now enter Prefetch/Data Abort automatically; the base-updated ARM7 abort model is applied to single transfers, LDM/STM and Thumb stack/multiple transfers, with block transfers completing after the first abort while suppressing later load-register updates. Full external ABORT-pin pipeline timing, exact per-access wait states and BIOS-driven retail boot traces remain outstanding.
- [x] CPU-local IME/IE/IF interrupt controller with pending requests, masking, master enable and write-one-to-clear acknowledgement (unit-tested).
- [x] Four timer channels per CPU with prescalers, reload/counter registers, overflow IRQs and cascade chaining (unit-tested).
- [x] Initial four-channel DMA controller per CPU with register model, immediate/event-triggered transfers, address stepping and completion IRQs (unit-tested).
- [x] Initial IPCSYNC synchronization register and bidirectional 16-word IPC FIFO with status/error flags (unit-tested).
- [x] Machine-level I/O dispatch for CPU-local IME/IE/IF, timer and DMA registers, IPCSYNC/FIFOCNT/FIFOSEND/FIFORECV, byte/halfword lane merging, and CPU-local DISPSTAT/VCOUNT state in `NDSConsole`.
- [x] ARM9 and ARM7 IRQ lines connected to their CPU cores; KEYCNT rising-condition events request the ARM7 keypad IRQ.
- [x] Per-CPU VBlank, HBlank and VCOUNT status/IRQ generation from DISPSTAT enables, plus VBlank DMA triggers for both CPUs and HBlank DMA triggers for ARM9. Scanline execution is split into visible and HBlank intervals and advances the dual-core scheduler across both intervals.
- [x] Initial IPC FIFO empty/non-empty IRQ edge tracking, including enable-time conditions and transition regressions; IPCSYNC remote IRQ request coverage.
- [ ] Replace the provisional scanline/2:1 timing model with dot-accurate shared-bus arbitration and instruction wait states; add hardware-backed timing tests.
- [x] Add CPU-specific DMA event dispatch for VBlank, HBlank, display-start, main-memory-display, game-card, GBA-slot, sound-FIFO and geometry-FIFO timing codes. Synthetic machine tests cover game-card requests on both CPUs and the ARM7 sound-FIFO / ARM9 geometry-FIFO request paths.
- [ ] Connect game-card, sound-FIFO, geometry-FIFO and GBA-slot event hooks to fully implemented peripheral request conditions; these peripherals are not yet complete. ARM9 HBlank and both-CPU VBlank timing codes are dispatched separately; ARM7 timing code 2 is not treated as HBlank.
- [x] IPC FIFO empty/non-empty IRQ edge tracking, disabled-FIFO last-read behaviour, and independent send-FIFO reset semantics (clearing a sender's queue does not clear its receive-data latch), with synthetic transition and acknowledgement tests.
- [ ] Validate IPC FIFO IRQ edge semantics against hardware/test ROMs and implement any missing hardware-specific reset/disable edge behaviour.
- [x] Initial software renderer for tiled text backgrounds and regular non-affine tiled OBJ sprites on both 2D engines (4bpp/8bpp BGs, scrolling, 256/512 map sizes, tile flips, palette banks, BG priority, regular OBJ shapes/sizes/flips and OBJ priority), plus vertical dual-screen composition and POWCNT1 screen swap (synthetic tests; partial renderer only).
- [x] Affine BG2/BG3 rendering for 2D modes 1 and 2 on both engines, including signed 8.8 transformation coefficients, signed 28-bit reference points, wraparound, 8bpp tile maps and palette lookup (synthetic identity-transform coverage).
- [x] Engine-B I/O register writes across its full 4 KiB register window; the previous write decoder stopped at 0x04001000 and silently discarded every engine-B register write. Added independent engine-B register readback and composition coverage.
- [x] First software 3D rasterization stage: six-plane homogeneous clipping before perspective division, viewport projection, barycentric depth interpolation, per-pixel depth testing and framebuffer output composited through engine-A BG0 when DISPCNT bit 3 is enabled (synthetic overlapping-triangle and side-plane clipping tests). This is not yet the DS geometry FIFO or full GPU.
- [ ] Both 2D engines: remaining extended tiled BG formats, remaining hardware window priority/mask edge cases, full blending, display capture, scanline timing and exact layer priorities. First-target brightness-up/down is implemented for selected BG, OBJ and backdrop targets with synthetic tests; full hardware interaction and edge cases remain to be validated. Initial engine-A bitmap OBJ RGB555 sampling with ATTR2 alpha and a transparent-pixel regression is implemented; exact OBJ bitmap base/boundary semantics and engine-B coverage still require hardware validation. Initial affine OBJ transforms, WIN0/WIN1 masks, OBJ-window mask selection and semi-transparent OBJ alpha blending have synthetic coverage.
- [x] First-pass DS BG mode routing: mode 3 uses text BG2 plus extended BG3, mode 4 uses affine BG2 plus extended BG3, and mode 5 uses extended BG2/BG3. Extended tiled maps use 16-bit entries (tile index, flips and palette slot), with 8bpp tiles; indexed and direct-color bitmap formats, affine reference transforms, size variants, transparency and BG mosaic are covered by framebuffer tests. Per-BG mosaic also covers text/affine and BG0 3D inputs; per-object mosaic is covered by framebuffer regressions. Main-engine mode 6 BG2 large 256-color bitmap is now implemented for size codes 0/1 with a synthetic framebuffer test. Display capture now supports the DISPCAPCNT source modes (composited/3D source A, LCDC VRAM source B, and A+B RGB555 blending), VRAM read/write bank and offset selection, all four capture dimensions, and the main-memory display FIFO pixel path. FIFO writes at 04000068 enqueue two RGB555 pixels per word; capture consumes them in scan order. Tests cover one-shot completion, RGB555 output, FIFO source capture, and A+B blending. Remaining graphics work includes FIFO underflow/threshold and DMA timing, exact per-scanline capture start/end behavior, mode-6 VRAM edge cases, full BG priority/window/blending semantics, engine-B reference tests and hardware validation. Bitmap OBJ RGB555 rendering and ATTR2 alpha blending have initial implementation and synthetic tests; mapping/boundary details still need reference validation.
- [x] Initial GX command FIFO and decoder for matrix mode, push/pop, identity, MTX_LOAD_4x4/4x3, MTX_MULT_4x4/4x3/3x3, scale/translation, color, polygon alpha attributes, BEGIN/END, VTX_16/VTX_10/VTX_XY/VTX_XZ/VTX_YZ/VTX_DIFF, the VIEWPORT command and triangle/quad/strip assembly. Multiword commands remain queued until all parameters are present (synthetic matrix/FIFO/vertex tests). This is still a limited command subset; packed FIFO register semantics, remaining geometry commands and hardware stack/error flags remain.
- [x] Initial affine OBJ sampling using OAM affine parameter matrices, double-size bounds and semi-transparent OBJ pixels; window 0/1 region masks and basic alpha blending for semi-transparent OBJ over selected second targets are implemented. Per-object horizontal/vertical OBJ mosaic sampling is now included with a synthetic framebuffer regression.
- [ ] 3D normal/light pipeline, texture coordinate generation, perspective-correct interpolation, texture formats/palettes and texture sampling, translucency ordering, edge marking, fog and accurate polygon ID/depth/priority semantics. Homogeneous clipping is implemented in the initial rasterizer.
- [x] Host-injected ten-button KEYINPUT state, active-low register reads for both CPUs, read-only semantics, and KEYCNT OR/AND match logic with rising-condition IRQ callback wired to the machine's ARM7 interrupt controller (synthetic tests).
- [x] Lower-screen pointer events are routed through the console API into a first-pass ARM7 SPI touchscreen ADC, with X/Y and contact-pressure channels and synthetic SPI tests. ADC calibration, transfer timing/edge cases, lid and microphone remain outstanding.
- [x] Initial 16-channel DS sound engine with timer-driven PCM8/PCM16 and IMA ADPCM playback, per-channel volume and stereo pan, PCM looping/one-shot playback, ARM7 bus sample reads, host-rate sample generation and master output enable/volume. Synthetic tests cover ADPCM predictor/index decoding, low-nibble-first ordering, terminal-sample lifetime and scheduler-slice partition invariance. Initial timer-driven square-wave channels 8-13 and 15-bit noise channels 14-15 are implemented with synthetic phase/LFSR tests; sound capture, channel IRQs, exact waveform tables and hardware-accurate audio timing remain outstanding.
- [ ] Sound capture and cycle-accurate audio synchronization; touchscreen ADC calibration and exact SPI timing, lid and microphone abstraction. Initial PSG/noise generation is implemented but awaits hardware/reference validation.
- [ ] Versioned machine save states, Game Card command/FIFO protocol, cartridge save devices and hardware-ROM compatibility tests. Initial direct-ROM loading, WASM factory registration, Nintendo DS frontend system definition, dual-screen layout, generic pointer routing and audio/display bindings are integrated; end-to-end browser execution still requires CI and runtime validation.

The current bus is an early development slice, not a claim of accurate or usable
Nintendo DS emulation. In particular, open-bus behaviour, complete shared-WRAM
banking, VRAM overlap/priority, I/O side effects and bus timing still need hardware
validation.

### Hardware follow-up

- [x] Fixed per-bank LCDC VRAM addresses.
- [x] DISPCNT is read as 32 bits: extended palettes and engine-A character/screen base offsets now take effect.
- [x] Master brightness on both engines (applied per frame, not per scanline).
- [x] ARM9 divider and square-root unit (calculation latency not modelled).
- [x] Cartridge backup over AUXSPI (EEPROM and FLASH), persisted through the
  console battery-RAM interface. Chip size is not auto-detected (64 KiB EEPROM
  by default, otherwise taken from an imported `.sav`); AUXSPI is accessible to
  both CPUs regardless of EXMEMCNT.

- [x] Geometry FIFO and command ports, SWAP_BUFFERS, GBATEK fixed-point and
  matrix layouts.
- [x] Texture formats 1-4, 6 and 7 with perspective correction and modulation.
- [x] GXSTAT, geometry FIFO IRQ and DMA, matrix stacks (store/restore,
  position+vector mode), RAM_COUNT and matrix result registers. FIFO timing is
  not modelled: commands complete immediately.
- [ ] 3D: 4x4 compressed textures, texcoord modes 2/3, decal/toon/shadow
  modes and VBlank-timed swap.
- [x] Lighting (NORMAL, materials, four lights), per-vertex colors and alpha
  blending. The specular term is approximated; same-ID translucent rejection
  is not modelled.

## Commercial ROM boot

- [x] ARM9 immediate operands, halfword stores, ARM-state SWI and high vectors.
- [x] Replacement BIOS (IRQ trampolines, Halt/IntrWait, copy, math, CRC and
  decompression calls) used when no BIOS dumps are loaded.
- [x] `nds_diag <rom.nds> [frames]` headless boot report.
- [x] ARM7 real-time clock serial port, following the host clock (alarm
  interrupts and date writes are not modelled).
- [x] Read-only firmware flash over SPI with generated user settings, also
  copied to main RAM on direct boot.
- [x] Game card commands 00, 90, 9F, B7 and B8, without KEY1/KEY2 encryption.
- [ ] Still required by retail games: encrypted card
  commands, ARM7 sound driver paths, LDM exception return on ARM9.

## Phase 2 — hardware completion

Phase 2 starts after the initial machine integration milestone. Work is ordered
around hardware-visible behaviour and end-to-end integration rather than adding
isolated register stubs.

### Phase 2 work packages

1. **2D engines:** finish remaining extended BG formats and mode 6, OBJ bitmap modes,
   exact layer/window priority, brightness/blending and display capture. Add
   mode-by-mode pixel tests for both engines and VRAM bank combinations.
2. **3D engine:** complete GX FIFO/register semantics and geometry commands,
   matrix stack/error handling, lighting and normals, texture coordinate
   generation, texture/palette formats, polygon translucency ordering, fog and
   edge marking. Add command-stream and framebuffer reference tests.
3. **Input and audio:** implement touch ADC calibration/sample state, lid and
   microphone interfaces; add ADPCM, PSG/noise, sound capture and channel IRQs
   to the APU, then synchronize audio to machine time.
4. **Cartridge and DMA producers:** implement game-card command/FIFO and ROMCTRL
   timing, KEY1/KEY2 handling, save devices, and connect actual peripheral DMA
   request conditions (including sound FIFO and geometry FIFO).
5. **Timing and shared bus:** replace synchronous DMA copies and provisional
   scanline scheduling with shared-bus arbitration, wait states, CPU stalls and
   dot-level event ordering. Validate interrupt and IPC edge semantics against
   public hardware test ROMs.
6. **Persistence and integration:** implement versioned machine save states,
   frontend dual-screen/touch/audio/control integration, WASM compatibility and
   documented homebrew boot tests.

### Phase 2 entry criteria

- The existing fast native suite, frontend checks and WASM build must pass.
- Each new hardware slice must include regression tests and update this tracker.
- Synthetic tests are necessary but not sufficient: hardware-sensitive behaviour
  must be compared with public test ROMs or documented reference traces.
- Do not mark the emulator complete or the pull request ready while major
  hardware blocks or compatibility tests remain outstanding.

## Validation strategy

Use synthetic unit tests for each component, then public/homebrew test ROMs for
integration. Record the exact test ROM, expected behaviour, observed behaviour,
and build target (native or WebAssembly). Do not bundle Nintendo BIOS, firmware,
keys, or commercial ROMs. Required system files must be supplied by the user.

## References

- [ARM946E-S Technical Reference Manual (ARM DDI 0201D)](https://documentation-service.arm.com/static/5e8e3ee588295d1e18d3aa82)
- [melonDS](https://github.com/melonDS-emu/melonDS)
- [DeSmuME](https://github.com/TASEmulators/desmume)
- [GBATEK](https://problemkaputt.de/gbatek.htm)


### Phase 2 audio follow-up
- Added IMA ADPCM channel decoding: the 32-bit predictor/index header is loaded on START, packed sample data is consumed low-nibble first, and the 89-entry step table/index adjustment clamps predictor and index to their legal ranges. Added a synthetic regression that checks positive and negative nibble deltas.
- ADPCM looping is intentionally not claimed: correct loop predictor restoration and loop-point semantics still need hardware/reference validation. Initial PSG duty channels and noise LFSR generation are implemented with synthetic tests; capture, channel IRQs and exact timer/audio timing remain open. The APU is now connected to the machine's frame scheduler, but that does not make the audio timing cycle-accurate.


### Audio robustness follow-up
- Corrected one-shot channel termination so the final PCM/ADPCM sample remains active for its full timer interval; the channel clears on the next sample tick rather than dropping the terminal sample before the mixer can emit it.
- Added a regression for ADPCM terminal-sample lifetime and a partition-invariance test comparing one 2,130-cycle APU update with three 710-cycle updates. This validates host-frame/counter continuity across scheduler slices, not dot-accurate hardware timing.


### BIOS startup integration follow-up
- Exposed exact-size, user-supplied ARM9/ARM7 BIOS loading through NDSConsole.
- When both BIOS images are available, loading a cartridge now starts ARM9 at its high BIOS reset mapping (0xFFFF0000) and ARM7 at 0x00000000. Without both images, the existing direct-boot path remains available for development/homebrew tests.
- Added a console-level regression checking BIOS mapping and that the cartridge's direct-boot payload has not been copied into RAM in BIOS mode. This is reset-vector entry only: secure-area decryption, firmware settings hand-off, BIOS services and commercial-game boot compatibility are not claimed.


### Phase 3 — extended 2D background boundary follow-up
- Added explicit engine-B extended direct-color bitmap address-window checks. The renderer now rejects pixels outside the engine-B 128 KiB BG window rather than allowing a larger bitmap layout to alias beyond the physical engine address space. Regression coverage exercises a valid 256x256 direct-color pixel and an out-of-window 512x512 coordinate. This covers the tested boundary, not the complete mode-by-mode hardware reference matrix.


### Phase 3 — layer ordering and blending follow-up
- The per-pixel compositor now retains the two foremost visible BG layers, interleaves the selected OBJ by priority, and resolves alpha blending against the actual immediately underlying layer (including backdrop), rather than treating a set BLDCNT target bit as permission to blend against an unrelated layer. Semi-transparent OBJ and bitmap OBJ alpha use the underlying layer's target bit; brightness effects are applied only to the selected first target and do not override alpha composition. Added BG0/BG1 two-layer blending and corrected the OBJ-over-backdrop fixture to enable backdrop as the second target.


### Phase 3 — display capture validation follow-up
- Capture now distinguishes the three defined DISPCAPCNT source selections (A, B and A+B) from reserved source mode 3; reserved mode no longer falls through to A+B and overwrite VRAM. Source-B VRAM routing is required only when B participates, and the selected bank must be LCDC-mapped. Added coverage for 128x128 capture at the final legal 32 KiB offset, existing 256x64/256x128/256x192 paths, FIFO source capture, independent LCDC VRAM source/destination routing, A+B blending and reserved-mode non-write behaviour. Capture remains frame-batched in NDSVideo; exact dot-level capture start/end and FIFO-threshold DMA scheduling still require machine-scheduler integration and hardware-reference validation.


### Phase 4 — GX geometry, texture and polygon pipeline follow-up
- GXSTAT now derives FIFO-empty, FIFO-less-than-half-full and geometry-busy flags from queued commands, active vertex lists and pending polygon-buffer work. FIFO IRQ modes are level conditions rather than unconditional assertions. Packed command decoding consumes only the parameter count belonging to each command and retains later command parameters.
- Added format-5 4×4 texture decoding, including the Slot 0/2 texel blocks, Slot 1 per-block palette metadata, all four interpolation/transparency modes and palette addressing. Synthetic coverage exercises each mode and transparent texels.
- Corrected texture-coordinate generation mode 1 and added modes 2 (normal source) and 3 (vertex source), using the texture matrix's first two columns.
- Added decal and toon/highlight polygon shading, alpha-test thresholding, fog table/depth processing, polygon-ID edge marking, Z/W depth selection, translucent auto-sort/manual-sort selection, and a shadow mask path.
- SWAP_BUFFERS now separates submitted polygon data from the next geometry list and presents the pending list at the machine VBlank boundary. The bus initializes CLEAR_DEPTH to its hardware reset value.
- Remaining limitations are explicit: shadow-volume front/back-face semantics are not yet a complete hardware stencil implementation; exact per-fragment fog interpolation, edge expansion/antialiasing, all polygon ordering corner cases, full matrix/vector inverse-transpose behavior, BOX_TEST/POS_TEST/VEC_TEST results, cycle-accurate GX FIFO stalls, and reference-ROM scene validation remain open. These commits do not claim a fully hardware-accurate or compatibility-complete 3D engine.


### GX test commands and FIFO status follow-up
- Implemented BOX_TEST, POS_TEST and VEC_TEST command handling and their GXSTAT/POS_RESULT/VEC_RESULT readback registers. BOX_TEST transforms all eight corners and checks the six homogeneous clip planes; POS_TEST updates the inherited vertex coordinate; VEC_TEST uses the directional matrix.
- Corrected GXSTAT's FIFO IRQ encoding: mode 1 is the less-than-half-full level and mode 2 is the empty level. Added FIFO entry-count, test-busy and box-result status fields, plus regression coverage for all three test commands and both IRQ modes.
- Corrected A3I5 alpha expansion to use the hardware's intermediate 5-bit expansion.
- These command tests execute synchronously here; hardware command latency and exact BOX_TEST boundary behavior still need reference validation.


### GX directional-matrix correction
- Matrix mode 2 now updates the directional matrix using the inverse-transpose of the position transform's upper-left 3x3, excluding translation. This correctly handles non-uniform scale and shear for normals, light vectors and VEC_TEST.
- Singular transforms use a deterministic identity directional fallback instead of propagating NaN/Inf through lighting.
- Added a non-uniform-scale VEC_TEST regression (2x, 4x, 1x must produce 1/2, 1/4, 1).


### GX shadow-volume follow-up
- Replaced the previous per-pixel darkening shortcut with the two-pass shadow-volume protocol: ID 0 back-face polygons write the depth-qualified stencil mask without touching color/depth; nonzero-ID polygons shade only unmasked pixels whose receiver polygon ID differs, then consume the mask.
- Shadow shading uses the polygon alpha and normal framebuffer blend path. Fog eligibility is the conjunction of the receiver's stored fog flag and the shadow polygon fog flag.
- Added a synthetic receiver + rear/front shadow-volume scene exercising manual ordering and ID rejection.


### GX FIFO timing and pipeline follow-up
- Added a four-entry command pipe in front of the 256-entry FIFO accounting, cycle-budgeted command execution and per-command 33.51 MHz latency based on the hardware timing table (including the additional 30 cycles for matrix multiply/translate in mode 2).
- GXSTAT FIFO occupancy, empty/half-full flags and geometry-busy now distinguish the four-entry pipe from the 256-entry FIFO. Invalid command indices are ignored rather than consuming a phantom parameter.
- ARM9 scheduler peripheral ticks advance the geometry engine. A swap command waits for the VBlank hand-off and blocks subsequent geometry execution; issuing SWAP_BUFFERS inside BEGIN/END locks the geometry engine, matching the documented unrecoverable hardware lock-up.
- Added a timing regression for the 19-cycle MTX_IDENTITY command. This is a cycle-accounted command pipeline; bus-level wait-state integration for a full FIFO remains limited by the current synchronous IO callback interface and still needs further validation.


### GX fog interpolation and anti-aliasing
- Fog density is now interpolated linearly between the 32 programmed depth boundaries, including the zero-step boundary case and alpha-only mode. Depth selection follows the Z/W swap flag.
- Added four-sample edge coverage for opaque polygon pixels when DISP3DCNT anti-aliasing is enabled. The sample barycentrics are averaged for perspective-correct interpolation; only partially covered edge pixels receive fractional alpha, while translucent polygons remain un-antialiased.
- Added framebuffer regressions for a midpoint fog density and partially covered opaque edges.


### GX depth, shadow fog and edge-marking correctness
- Z-buffer values are normalized from clip-space Z into the 15-bit depth range; W-buffer values are converted from the hardware's 12.3 W coordinate into the same range. Fog now samples the selected depth buffer directly and saturates density 127 to full density 128.
- Shadow pass two now reuses the ordinary alpha/fog pixel path, while preserving the receiver's depth and polygon ID. Its fog flag is the AND of the receiver and shadow polygon flags.
- Edge marking now tracks opaque candidates separately from translucent pixels, expands against the four neighboring pixels and compares screen-border pixels against CLEAR_COLOR/CLEAR_DEPTH rear-plane attributes.
- Added a polygon-ID edge-color scene regression.

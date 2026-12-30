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
- [x] Implement ARM condition-code evaluation.
- [x] Implement a reusable 32-bit add-with-carry primitive.
- [x] Add native tests for reset, register bounds, condition codes and ALU flags.
- [x] Implement mode-dependent banked registers (FIQ R8-R14, exception SP/LR).
- [x] Implement per-exception-mode SPSRs and guarded SPSR access.
- [x] Implement exception entry, interrupt masks and CPSR-restoring exception return.
- [x] Implement ARM data-processing instructions (AND/EOR/SUB/RSB/ADD/ADC/SBC/RSC/TST/TEQ/CMP/CMN/ORR/MOV/BIC/MVN).
- [x] Implement ARM Operand2 immediate rotation and immediate/register barrel shifts (LSL/LSR/ASR/ROR/RRX), including carry edge cases.
- [x] Implement ARM condition checks, arithmetic/logical flag updates and PC writes for data-processing instructions.
- [x] Implement ARM B/BL branch execution with signed PC-relative offsets and link-register updates.
- [x] Implement ARM MUL/MLA and signed/unsigned long multiply/accumulate, with architectural N/Z flag semantics.
- [x] Implement SWP/SWPB atomic exchange instructions.
- [x] Add an injectable memory interface and implement ARM single word/byte LDR/STR addressing modes.
- [x] Implement ARM LDRH/STRH/LDRSB/LDRSH addressing and sign extension.
- [x] Implement ARM halfword/signed transfers, LDM/STM block transfers, MRS/MSR and SWI exception entry.
- [ ] Complete Thumb instruction decoding and execution (ALU, high-register/BX, immediate/register transfers, signed/halfword transfers, literal, SP-relative, PUSH/POP, LDM/STM and branch groups are implemented; validate all corner cases).
- [x] Add an instruction-step entry point that fetches ARM/Thumb opcodes through the memory callbacks and models architectural PC pipeline reads.
- [ ] Add cycle-accurate bus timing, pipeline refill/flush timing and interrupt sampling.

### Phase 2 — GBA system bus and memory

- [x] Add a platform-independent GBA bus and attach the ARM7TDMI memory callbacks.
- [x] Implement the 16 KiB BIOS window, including BIOS-only visibility and a BIOS data latch.
- [x] Implement mirrored EWRAM (256 KiB) and IWRAM (32 KiB).
- [x] Implement palette RAM, VRAM (including the 0x06018000 mirror), and OAM.
- [x] Implement byte, halfword and word access paths, including palette/VRAM byte replication and ignored OAM byte writes.
- [x] Add open-bus fallback for unmapped reads.
- [x] Map cartridge ROM across the Game Pak ROM windows and mirror images smaller than the window.
- [x] Implement SRAM, Flash 64 KiB/128 KiB command handling and serial EEPROM 512 B/8 KiB block transfers.
- [x] Add deterministic native tests for memory mirrors, BIOS access, ROM mapping, video-memory access widths, SRAM, Flash and EEPROM.

The current bus is the memory-map foundation, not a cycle-accurate bus. I/O addresses have backing storage but peripheral register side effects, access wait states, DMA arbitration and region-specific open-bus details are implemented in later milestones. BIOS and save-device images are supplied by the host; no copyrighted BIOS or ROM is bundled. Save-device type is currently selected explicitly by the cartridge loader rather than inferred from every commercial ROM header.

### Phase 3 — Peripherals

- [ ] Implement interrupts, timers and DMA.
- [ ] Implement the PPU (tile, bitmap and affine modes, sprites, windows and blending).
- [ ] Implement audio channels and direct sound FIFO.
- [ ] Implement keypad input.

### Phase 4 — Console integration

- [ ] Implement `GBAConsole : Console` with 240x160 RGBA output.
- [ ] Implement frame stepping and audio sample generation.
- [ ] Implement save states and cartridge battery RAM.
- [ ] Register the `gba` system in the WASM factory and frontend.
- [ ] Add synthetic integration tests and public test-ROM coverage.

## Accuracy and testing policy

Each milestone must include deterministic native tests. CPU instruction tests
must validate result registers, CPSR flags, PC behaviour and cycle counts. The CPU can fetch and execute supplied ARM/Thumb opcodes through injected memory
callbacks. ARM coverage includes data processing, multiply/long multiply, SWP, branches, single and
halfword transfers, block transfers, PSR transfers and SWI. Thumb coverage includes
ALU, high-register operations/BX, immediate/register transfers, signed/halfword
transfers, literal loads, SP-relative operations, PUSH/POP, LDM/STM and branches.
The implementation is still not cycle-accurate: bus wait states, pipeline refill
costs, interrupt sampling, a complete ARMv4T conformance suite and hardware quirks
remain to be validated. User-bank LDM/STM forms are explicitly rejected when not
implemented rather than silently claiming architectural support.

Peripheral tests must validate register side effects and timing. Commercial-game
compatibility must not be advertised until CPU, bus, PPU, audio and cartridge
paths are integrated and validated together.

This initial CPU foundation is not yet a bootable GBA emulator.

# Keep assert-based test checks active even when the project is configured
# with CMAKE_BUILD_TYPE=Release (which otherwise defines NDEBUG).
add_compile_options("$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-UNDEBUG>")

# Backward-compatible multi-display and optional pointer-input defaults.
add_executable(console_display_api console_display_api.cc)
target_link_libraries(console_display_api PRIVATE emulator_options)
add_test(NAME console.display_api COMMAND console_display_api)

# Nintendo DS separate user-supplied ARM9/ARM7 BIOS images and read-only boot maps.
add_executable(nds_bios_mapping nds/bios_mapping.cc)
target_link_libraries(nds_bios_mapping PRIVATE nds_bus)
add_test(NAME nds.bios_mapping COMMAND nds_bios_mapping)

# Nintendo DS PCM8/PCM16 channel playback, pan, looping and master control.
add_executable(nds_audio_pcm nds/audio_pcm.cc)
target_link_libraries(nds_audio_pcm PRIVATE nds_apu)
add_test(NAME nds.audio_pcm COMMAND nds_audio_pcm)

# Nintendo DS active-low ten-button KEYINPUT register and host key injection.
add_executable(nds_key_input nds/key_input.cc)
target_link_libraries(nds_key_input PRIVATE nds_bus)
add_test(NAME nds.key_input COMMAND nds_key_input)

# Nintendo DS memory-mapped peripheral callback dispatch and fallback.
add_executable(nds_io_dispatch nds/io_dispatch.cc)
target_link_libraries(nds_io_dispatch PRIVATE nds_bus)
add_test(NAME nds.io_dispatch COMMAND nds_io_dispatch)

# Nintendo DS initial memory bus: shared/main/private RAM and access widths.
add_executable(nds_bus_core nds/nds_bus.cc)
target_link_libraries(nds_bus_core PRIVATE nds_bus)
add_test(NAME nds.bus COMMAND nds_bus_core)

# Nintendo DS user-supplied slot-1 ROM storage and read-only bus window.
add_executable(nds_cartridge_rom nds/cartridge_rom.cc)
target_link_libraries(nds_cartridge_rom PRIVATE nds_bus)
add_test(NAME nds.cartridge_rom COMMAND nds_cartridge_rom)

# Nintendo DS engine-A/engine-B text BG rendering and screen composition.
add_executable(nds_video_composition nds/video_composition.cc)
target_link_libraries(nds_video_composition PRIVATE nds_video)
add_test(NAME nds.video_composition COMMAND nds_video_composition)

# Nintendo DS CPU-local IME/IE/IF interrupt controller.
add_executable(nds_interrupt_controller_core nds/interrupt_controller.cc)
target_link_libraries(nds_interrupt_controller_core PRIVATE nds_interrupt_controller)
add_test(NAME nds.interrupt_controller COMMAND nds_interrupt_controller_core)

# Nintendo DS timers: prescalers, overflow IRQs and cascade mode.
add_executable(nds_timer_core nds/timer.cc)
target_link_libraries(nds_timer_core PRIVATE nds_timer)
add_test(NAME nds.timer COMMAND nds_timer_core)

# Nintendo DS DMA channels: immediate/timed transfers and IRQ signalling.
add_executable(nds_dma_core nds/dma.cc)
target_link_libraries(nds_dma_core PRIVATE nds_dma)
add_test(NAME nds.dma COMMAND nds_dma_core)

# Nintendo DS IPC synchronization and bidirectional FIFO.
add_executable(nds_ipc_core nds/ipc.cc)
target_link_libraries(nds_ipc_core PRIVATE nds_ipc)
add_test(NAME nds.ipc COMMAND nds_ipc_core)

# Nintendo DS deterministic ARM9/ARM7 instruction-boundary scheduling.
add_executable(nds_scheduler_core nds/scheduler.cc)
target_link_libraries(nds_scheduler_core PRIVATE nds_scheduler)
add_test(NAME nds.scheduler COMMAND nds_scheduler_core)

# ARM946E-S CP15 control registers and ITCM/DTCM overlays.
add_executable(nds_cp15_core nds/cp15.cc)
target_link_libraries(nds_cp15_core PRIVATE nds_cp15)
add_test(NAME nds.cp15 COMMAND nds_cp15_core)

# Nintendo DS ARM7TDMI core connected to the DS bus and executing a synthetic
# program from main RAM (BIOS mapping and IRQ wiring are not part of this slice).
add_executable(nds_arm7_integration nds/arm7_integration.cc)
target_link_libraries(nds_arm7_integration PRIVATE nds_arm7)
add_test(NAME nds.arm7_integration COMMAND nds_arm7_integration)

# ARM9 data/instruction memory path with CP15 ITCM/DTCM overlays.
add_executable(nds_arm9_memory_test nds/arm9_memory.cc)
target_link_libraries(nds_arm9_memory_test PRIVATE nds_arm9_memory)
add_test(NAME nds.arm9_memory COMMAND nds_arm9_memory_test)

# ARM946E-S banked registers, SPSRs and exception-entry state.
add_executable(nds_arm9_state_core nds/arm9_state.cc)
target_link_libraries(nds_arm9_state_core PRIVATE nds_arm9_state)
add_test(NAME nds.arm9_state COMMAND nds_arm9_state_core)

# Initial ARM946E-S ARM-state data-processing, branch and BX execution.
add_executable(nds_arm9_execution nds/arm9_execution.cc)
target_link_libraries(nds_arm9_execution PRIVATE nds_arm9)
add_test(NAME nds.arm9_execution COMMAND nds_arm9_execution)

# Native test runners. ROMs are not stored in the repository: point
# TEST_ROMS_DIR at a directory created by tests/fetch_roms.sh (default:
# <build dir>/test-roms). Tests whose ROM is missing are simply not registered.

set(TEST_ROMS_DIR "${CMAKE_BINARY_DIR}/test-roms" CACHE PATH
    "Directory containing the downloaded test ROMs")

# GBA console, video/audio output, save-state and battery-memory integration.
add_executable(gba_console_core gba/console_core.cc)
target_link_libraries(gba_console_core PRIVATE gba)
add_test(NAME gba.console COMMAND gba_console_core)

# GBA OBJ rendering: visibility, window masking, transparency and segmented scanlines.
add_executable(gba_ppu_obj gba/ppu_obj.cc)
target_link_libraries(gba_ppu_obj PRIVATE gba)
add_test(NAME gba.ppu_obj COMMAND gba_ppu_obj)

# GBA ARM7TDMI architectural state and instruction execution tests.
add_executable(arm7tdmi_core gba/arm7tdmi_core.cc)
target_link_libraries(arm7tdmi_core PRIVATE arm7tdmi)
add_test(NAME gba.arm7tdmi_core COMMAND arm7tdmi_core)

# GBA bus: memory regions, mirrors, BIOS, cartridge ROM and save memory.
add_executable(gba_bus_core gba/gba_bus.cc)
target_link_libraries(gba_bus_core PRIVATE gba_bus)
add_test(NAME gba.bus_core COMMAND gba_bus_core)

# GBA PSG: square envelopes/length, wave RAM, noise LFSR and save-state snapshot.
add_executable(gba_apu_core gba/apu_core.cc)
target_link_libraries(gba_apu_core PRIVATE gba)
add_test(NAME gba.apu_core COMMAND gba_apu_core)

# ARM/Thumb, HLE BIOS and interrupt regressions on the whole bus.
add_executable(gba_regressions gba/regressions.cc)
target_link_libraries(gba_regressions PRIVATE gba)
add_test(NAME gba.regressions COMMAND gba_regressions)

# NES MMC3 IRQ counter reload, enable and acknowledgement.
add_executable(nes_mmc3_irq nes/mmc3_irq.cc)
target_link_libraries(nes_mmc3_irq PRIVATE nes)
add_test(NAME nes.mmc3_irq COMMAND nes_mmc3_irq)

# Game Boy APU frame-sequencer length and envelope clocks.
add_executable(gb_apu_frame_sequencer gameboy/apu_frame_sequencer.cc)
target_link_libraries(gb_apu_frame_sequencer PRIVATE gameboy)
add_test(NAME gb.apu_frame_sequencer COMMAND gb_apu_frame_sequencer)

# NES PPU vblank/NMI line edge transitions.
add_executable(nes_nmi_edges nes/nmi_edges.cc)
target_link_libraries(nes_nmi_edges PRIVATE nes)
add_test(NAME nes.nmi_edges COMMAND nes_nmi_edges)

# NES CPU/PPU clock relationship and deterministic save-state timing.
add_executable(nes_ppu_timing nes/ppu_timing.cc)
target_link_libraries(nes_ppu_timing PRIVATE nes)
add_test(NAME nes.ppu_timing COMMAND nes_ppu_timing)

# Atari 2600 hardware components: RIOT RAM/I/O/timer and TIA rendering/WSYNC.
add_executable(atari2600_core atari2600/atari2600_core.cc)
target_link_libraries(atari2600_core PRIVATE atari2600)
add_test(NAME atari2600.core COMMAND atari2600_core)

# Atari 2600 cartridge mirroring, F8 bank switching and state restoration.
add_executable(atari2600_cartridge_core atari2600/cartridge_core.cc)
target_link_libraries(atari2600_cartridge_core PRIVATE atari2600)
add_test(NAME atari2600.cartridge COMMAND atari2600_cartridge_core)

add_executable(nes_rom_runner nes/nes_rom_runner.cc)
target_link_libraries(nes_rom_runner PRIVATE nes)

add_executable(nestest_cpu nes/nestest_cpu.cc)
target_link_libraries(nestest_cpu PRIVATE cpu65)

add_executable(gb_rom_runner gameboy/gb_rom_runner.cc)
target_link_libraries(gb_rom_runner PRIVATE gameboy)

add_executable(gb_frame_runner gameboy/gb_frame_runner.cc)
target_link_libraries(gb_frame_runner PRIVATE gameboy)

# Game Boy Color features (speed switch, banking, HDMA, palettes) on synthetic
# ROMs: no downloaded files needed.
add_executable(cgb_features gameboy/cgb_features.cc)
target_link_libraries(cgb_features PRIVATE gameboy)
add_test(NAME gb.cgb_features COMMAND cgb_features)

add_executable(gb_ppu_accuracy gameboy/ppu_accuracy.cc)
target_link_libraries(gb_ppu_accuracy PRIVATE gameboy)
add_test(NAME gb.ppu_accuracy COMMAND gb_ppu_accuracy)

add_executable(gb_cpu_interrupts gameboy/cpu_interrupts.cc)
target_link_libraries(gb_cpu_interrupts PRIVATE gameboy)
add_test(NAME gb.cpu_interrupts COMMAND gb_cpu_interrupts)

add_executable(gb_timer_accuracy gameboy/timer_accuracy.cc)
target_link_libraries(gb_timer_accuracy PRIVATE gameboy)
add_test(NAME gb.timer_accuracy COMMAND gb_timer_accuracy)

# LR35902 instruction timing: representative register, memory and branch cycles.
add_executable(gb_instruction_cycles gameboy/instruction_cycles.cc)
target_link_libraries(gb_instruction_cycles PRIVATE gameboy)
add_test(NAME gb.instruction_cycles COMMAND gb_instruction_cycles)

# Z80 core: hand-assembled programs (results, flags, T-states, interrupts), no
# downloaded files needed. The CP/M runner executes prelim/zexdoc/zexall.
add_executable(z80_core z80/z80_core.cc)
target_link_libraries(z80_core PRIVATE z80)
add_test(NAME z80.core COMMAND z80_core)

add_executable(z80_cpm_runner z80/z80_cpm_runner.cc)
target_link_libraries(z80_cpm_runner PRIVATE z80)

# Motorola 68000 core: one test per instruction (registers, memory, cycles)
# from the SingleStepTests/m68000 suite, downloaded by tests/fetch_roms.sh.
add_executable(m68000_sst m68000/m68000_sst.cc)
target_link_libraries(m68000_sst PRIVATE m68000)

# Sega VDP: Mode 4 rendering, ports, flags, interrupts and counters, driven
# through the CPU-visible ports (no downloaded files needed).
add_executable(sega_vdp_core sega_vdp/vdp_core.cc)
target_link_libraries(sega_vdp_core PRIVATE sega_vdp)
add_test(NAME sega_vdp.core COMMAND sega_vdp_core)

# Mega Drive VDP: ports, memories, planes, window, sprites, priorities,
# shadow/highlight, DMA, interrupts and timing, driven through the CPU-visible
# ports (no downloaded files needed).
add_executable(megadrive_vdp_core megadrive_vdp/vdp_core.cc)
target_link_libraries(megadrive_vdp_core PRIVATE megadrive_vdp)
add_test(NAME megadrive_vdp.core COMMAND megadrive_vdp_core)

# Mega Drive cartridge and bus: image formats, header, regions, battery RAM,
# SSF2 mapper, memory map, Z80 arbitration and banking, VDP/PSG/FM ports and
# controllers (no downloaded files needed).
add_executable(megadrive_bus_core megadrive_bus/bus_core.cc)
target_link_libraries(megadrive_bus_core PRIVATE megadrive)
add_test(NAME megadrive.bus COMMAND megadrive_bus_core)

# Mega Drive SMD interleaving and raw copier-header image formats.
add_executable(megadrive_image_core megadrive_cartridge/image_formats.cc)
target_link_libraries(megadrive_image_core PRIVATE megadrive)
add_test(NAME megadrive.image_formats COMMAND megadrive_image_core)

# Mega Drive console end to end: a hand-assembled 68000 program drives the VDP,
# DMA, PSG, Z80 and pad on the whole machine; picture, audio, save states and
# battery RAM are checked (no downloaded files needed).
add_executable(megadrive_console_core megadrive/console_core.cc)
target_link_libraries(megadrive_console_core PRIVATE megadrive)
add_test(NAME megadrive.console COMMAND megadrive_console_core)

# Yamaha YM2612: register protocol, pitch, levels, algorithms, feedback,
# envelopes, LFO, panning, DAC, timers, channel 3 special mode and resampling
# (no downloaded files needed).
add_executable(ym2612_core ym2612/ym_core.cc)
target_link_libraries(ym2612_core PRIVATE megadrive)
add_test(NAME ym2612.core COMMAND ym2612_core)

# Sega PSG: register protocol, tone/noise timing, volume curve, stereo and
# sample rate (no downloaded files needed).
add_executable(sega_psg_core sega_psg/psg_core.cc)
target_link_libraries(sega_psg_core PRIVATE sega_psg)
add_test(NAME sega_psg.core COMMAND sega_psg_core)

# Master System bus: memory map, mappers, ports, joypads, interrupts, timing
# and save states, plus a hand-assembled Z80 program running on the whole
# machine (no downloaded files needed).
add_executable(master_system_bus_core master_system/bus_core.cc)
target_link_libraries(master_system_bus_core PRIVATE mastersystem)
add_test(NAME master_system.bus COMMAND master_system_bus_core)

# Sega cartridge mapper, RAM and copier-header handling.
add_executable(sega_cartridge_core master_system/cartridge_core.cc)
target_link_libraries(sega_cartridge_core PRIVATE mastersystem)
add_test(NAME sega.cartridge COMMAND sega_cartridge_core)

# MasterSystem / GameGear consoles through the generic Console interface:
# picture size, RGBA output, audio, key mapping, battery RAM and save states.
add_executable(master_system_console_core master_system/console_core.cc)
target_link_libraries(master_system_console_core PRIVATE mastersystem)
add_test(NAME master_system.console COMMAND master_system_console_core)

add_executable(chip8_rom_runner chip8/chip8_rom_runner.cc)
target_link_libraries(chip8_rom_runner PRIVATE chip8)

# Battery-RAM API, on synthetic ROMs (no downloaded files needed).
add_executable(battery_roundtrip battery/battery_roundtrip.cc)
target_link_libraries(battery_roundtrip PRIVATE gameboy nes)
add_test(NAME battery.roundtrip COMMAND battery_roundtrip)

include(${CMAKE_CURRENT_LIST_DIR}/RomTests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/Z80Tests.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/M68000Tests.cmake)

# WebAssembly system registration factory (native construction contract).
add_executable(wasm_console_factory wasm/console_factory.cc ../src/wasm/console_factory.cc)
target_link_libraries(wasm_console_factory PRIVATE chip8 atari2600 gameboy gba mastersystem megadrive nes nds)
target_include_directories(wasm_console_factory PRIVATE ../src/wasm)
add_test(NAME wasm.console_factory COMMAND wasm_console_factory)

# Nintendo DS ARM9 divider and square-root unit.
add_executable(nds_math_unit nds/math.cc)
target_link_libraries(nds_math_unit PRIVATE nds)
add_test(NAME nds.math COMMAND nds_math_unit)

# Nintendo DS real-time clock serial protocol.
add_executable(nds_rtc_unit nds/rtc.cc)
target_link_libraries(nds_rtc_unit PRIVATE nds)
add_test(NAME nds.rtc COMMAND nds_rtc_unit)

# Nintendo DS firmware flash over SPI.
add_executable(nds_firmware_unit nds/firmware.cc)
target_link_libraries(nds_firmware_unit PRIVATE nds)
add_test(NAME nds.firmware COMMAND nds_firmware_unit)

# Nintendo DS cartridge backup memory over the AUXSPI registers.
add_executable(nds_backup_unit nds/backup.cc)
target_link_libraries(nds_backup_unit PRIVATE nds)
add_test(NAME nds.backup COMMAND nds_backup_unit)

# Nintendo DS geometry ports, SWAP_BUFFERS and texture mapping.
add_executable(nds_gx_texture_unit nds/gx_texture.cc)
target_link_libraries(nds_gx_texture_unit PRIVATE nds)
add_test(NAME nds.gx_texture COMMAND nds_gx_texture_unit)

# Nintendo DS geometry status, interrupt, DMA and matrix stacks.
add_executable(nds_gx_status_unit nds/gx_status.cc)
target_link_libraries(nds_gx_status_unit PRIVATE nds)
add_test(NAME nds.gx_status COMMAND nds_gx_status_unit)

# Nintendo DS lighting, vertex colors and translucent blending.
add_executable(nds_gx_lighting_unit nds/gx_lighting.cc)
target_link_libraries(nds_gx_lighting_unit PRIVATE nds)
add_test(NAME nds.gx_lighting COMMAND nds_gx_lighting_unit)

# Nintendo DS direct boot with the replacement BIOS.
add_executable(nds_hle_boot_unit nds/hle_boot.cc)
target_link_libraries(nds_hle_boot_unit PRIVATE nds)
add_test(NAME nds.hle_boot COMMAND nds_hle_boot_unit)

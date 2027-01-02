cmake_minimum_required(VERSION 3.20)

project(emulators-collection
    VERSION 1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ============================================================
# Dependencies
# ============================================================

include(FetchContent)

FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(nlohmann_json)

# ============================================================
# Common options
# ============================================================

option(WARNINGS_AS_ERRORS "Treat compiler warnings as errors (enabled in CI)" OFF)

add_library(emulator_options INTERFACE)

set(EMULATOR_WARNINGS
    -Wall
    -Wextra
    -pedantic
    -Wold-style-cast
)

target_compile_options(emulator_options
    INTERFACE
        "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:${EMULATOR_WARNINGS}>"
        "$<$<AND:$<BOOL:${WARNINGS_AS_ERRORS}>,$<CXX_COMPILER_ID:GNU,Clang,AppleClang>>:-Werror>"
)

target_include_directories(emulator_options
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# WebAssembly only: optimise for speed (the Emscripten toolchain's Release default
# is -O2) and let the linker inline across the emulator libraries. LTO must be
# requested when compiling *and* when linking, hence INTERFACE options on
# emulator_options, which every library and the final module already use.
if(EMSCRIPTEN)
    target_compile_options(emulator_options INTERFACE -O3 -flto)
    target_link_options(emulator_options INTERFACE -O3 -flto)
endif()

# ============================================================
# CHIP-8
# ============================================================

add_library(chip8 STATIC
    src/emulators/console/chip8/Chip8.cc
)

target_link_libraries(chip8
    PUBLIC
        emulator_options
        nlohmann_json::nlohmann_json
)

# ============================================================
# MOS 6502 core (shared by the Atari 2600 and the NES)
# ============================================================

add_library(cpu65 STATIC
    src/emulators/cpu/CPU65/CPU65.cc
    src/emulators/cpu/CPU65/setFlags.cc
)

target_link_libraries(cpu65
    PUBLIC
        emulator_options
        nlohmann_json::nlohmann_json
)

# ============================================================
# ARM7TDMI core (Game Boy Advance)
# ============================================================

add_library(arm7tdmi STATIC
    src/emulators/cpu/ARM7TDMI/ARM7TDMI.cc
)

target_link_libraries(arm7tdmi PUBLIC emulator_options)

# GBA system bus and memory map (built on top of the ARM7TDMI core).
add_library(gba_bus STATIC
    src/emulators/bus/gba_bus/GBABus.cc
    src/emulators/bus/gba_bus/GBABios.cc
)
target_link_libraries(gba_bus PUBLIC emulator_options arm7tdmi)

add_library(gba STATIC
    src/emulators/console/game_boy_advance/GBAConsole.cc
    src/emulators/ppu/gba_ppu/GBAPPU.cc
    src/emulators/controller/gba_controller/GBAController.cc
    src/emulators/audio/gba_apu/GBAAPU.cc
)
target_link_libraries(gba PUBLIC emulator_options gba_bus nlohmann_json::nlohmann_json)

# ============================================================
# Nintendo DS memory bus (initial hardware slice)
# ============================================================

add_library(nds_bus STATIC
    src/emulators/bus/nds_bus/NDSBus.cc
    src/emulators/firmware/nds_firmware/NDSFirmware.cc
)

target_link_libraries(nds_bus PUBLIC emulator_options)

# Nintendo DS 16-channel timer-driven PCM audio engine.
add_library(nds_apu STATIC
    src/emulators/audio/nds_apu/NDSAPU.cc
)
target_link_libraries(nds_apu PUBLIC emulator_options nds_bus)

# Nintendo DS dual 2D-engine tiled-background renderer and dual-screen compositor.
add_library(nds_hle STATIC
    src/emulators/bios/nds_hle/NDSHleBios.cc
)
target_include_directories(nds_hle PUBLIC src)
target_link_libraries(nds_hle PUBLIC emulator_options nds_bus)

add_library(nds_backup STATIC
    src/emulators/cartridge/nds_backup/NDSBackup.cc
)
target_include_directories(nds_backup PUBLIC src)
target_link_libraries(nds_backup PUBLIC emulator_options)

add_library(nds_math STATIC
    src/emulators/math/nds_math/NDSMath.cc
)
target_include_directories(nds_math PUBLIC src)
target_link_libraries(nds_math PUBLIC emulator_options)

add_library(nds_video STATIC
    src/emulators/ppu/nds_video/NDS2DEngine.cc
    src/emulators/ppu/nds_video/NDS3DEngine.cc
    src/emulators/ppu/nds_video/NDSVideo.cc
)
target_link_libraries(nds_video PUBLIC emulator_options nds_bus)

add_library(nds_interrupt_controller STATIC
    src/emulators/interrupt_controller/nds_interrupt_controller/NDSInterruptController.cc
)
target_link_libraries(nds_interrupt_controller PUBLIC emulator_options)

add_library(nds_timer STATIC
    src/emulators/timer/nds_timer/NDSTimer.cc
)
target_link_libraries(nds_timer PUBLIC emulator_options nds_interrupt_controller)

add_library(nds_dma STATIC
    src/emulators/dma/nds_dma/NDSDMA.cc
)
target_link_libraries(nds_dma PUBLIC emulator_options nds_interrupt_controller)

add_library(nds_ipc STATIC
    src/emulators/ipc/nds_ipc/NDSIPC.cc
)
target_link_libraries(nds_ipc PUBLIC emulator_options nds_interrupt_controller)

add_library(nds_scheduler STATIC
    src/emulators/scheduler/nds_scheduler/NDSScheduler.cc
)
target_link_libraries(nds_scheduler PUBLIC emulator_options nds_timer)

add_library(nds_cp15 STATIC
    src/emulators/cpu/nds_cp15/NDSCP15.cc
)
target_link_libraries(nds_cp15 PUBLIC emulator_options)

add_library(nds_arm7 STATIC
    src/emulators/cpu/nds_arm7/NDSARM7.cc
)
target_link_libraries(nds_arm7 PUBLIC emulator_options nds_bus arm7tdmi nds_interrupt_controller)

add_library(nds_arm9_memory STATIC
    src/emulators/bus/nds_arm9_memory/NDSARM9Memory.cc
)
target_link_libraries(nds_arm9_memory PUBLIC emulator_options nds_bus nds_cp15)

# ARM946E-S architectural register banking and exception-entry state.
add_library(nds_arm9_state STATIC
    src/emulators/cpu/nds_arm9_state/NDSARM9State.cc
)
target_link_libraries(nds_arm9_state PUBLIC emulator_options)

# ARM946E-S instruction execution core (initial ARM-state subset).
add_library(nds_arm9 STATIC
    src/emulators/cpu/nds_arm9/NDSARM9.cc
)
target_link_libraries(nds_arm9 PUBLIC emulator_options nds_arm9_state nds_cp15 nds_arm9_memory
                      nds_interrupt_controller)

# Nintendo DS machine integration (direct boot, no BIOS).
add_library(nds STATIC
    src/emulators/console/nds/NDSConsole.cc
    src/emulators/rtc/nds_rtc/NDSRTC.cc
)
target_link_libraries(nds PUBLIC emulator_options nds_apu nds_arm7 nds_arm9
                      nds_scheduler nds_video nds_math nds_backup nds_hle nds_dma nds_ipc nds_interrupt_controller)

# ============================================================
# Atari 2600
# ============================================================

add_library(atari2600 STATIC
    src/emulators/console/atari2600/Atari2600.cc
    src/emulators/audio/TIA1A/TIAAudio.cc
    src/emulators/ppu/TIA1A/TIA1A.cc
    src/emulators/bus/atari2600_bus/Atari2600Bus.cc
    src/emulators/cartridge/atari2600_cartridge/Atari2600Cartridge.cc
    src/emulators/processor/MOS6532/MOS6532.cc
)

target_link_libraries(atari2600
    PUBLIC
        emulator_options
        cpu65
        nlohmann_json::nlohmann_json
)

# ============================================================
# Game Boy
# ============================================================

add_library(gameboy STATIC
    src/emulators/console/game_boy/GameBoy.cc
    src/emulators/cpu/LR35902/LR35902.cc
    src/emulators/cpu/LR35902/instructionSet.cc
    src/emulators/cpu/LR35902/prefixInstructionSet.cc
    src/emulators/ppu/game_boy_ppu/GameBoyPPU.cc
    src/emulators/bus/game_boy_bus/GameBoyBus.cc
    src/emulators/timer/game_boy_timer/GameBoyTimer.cc
    src/emulators/interrupt_controller/game_boy_interrupt_controller/GameBoyInterruptController.cc
    src/emulators/cartridge/game_boy_cartridge/GameBoyCartridge.cc
    src/emulators/controller/game_boy_controller/GameBoyController.cc
    src/emulators/audio/APU/APU.cc
)

target_link_libraries(gameboy
    PUBLIC
        emulator_options
        nlohmann_json::nlohmann_json
)

# ============================================================
# Zilog Z80 core (shared by the Sega Master System and Game Gear)
# ============================================================

add_library(z80 STATIC
    src/emulators/cpu/Z80/Z80.cc
)

target_link_libraries(z80
    PUBLIC
        emulator_options
        nlohmann_json::nlohmann_json
)

# ============================================================
# Motorola 68000 core (Sega Mega Drive main CPU)
# ============================================================

add_library(m68000 STATIC
    src/emulators/cpu/M68000/M68000.cc
)

target_link_libraries(m68000
    PUBLIC
        emulator_options
        nlohmann_json::nlohmann_json
)

# ============================================================
# Sega VDP (Master System / Game Gear video chip)
# ============================================================

add_library(sega_vdp STATIC
    src/emulators/ppu/sega_vdp/SegaVDP.cc
)

target_link_libraries(sega_vdp
    PUBLIC
        emulator_options
        nlohmann_json::nlohmann_json
)

# ============================================================
# Sega PSG (SN76489 sound chip of the Master System / Game Gear)
# ============================================================

add_library(sega_psg STATIC
    src/emulators/audio/sega_psg/SegaPSG.cc
)

target_link_libraries(sega_psg
    PUBLIC
        emulator_options
        nlohmann_json::nlohmann_json
)

# ============================================================
# Mega Drive VDP (315-5313, Mode 5)
# ============================================================

add_library(megadrive_vdp STATIC
    src/emulators/ppu/megadrive_vdp/MegaDriveVDP.cc
)

target_link_libraries(megadrive_vdp
    PUBLIC
        emulator_options
        nlohmann_json::nlohmann_json
)

# ============================================================
# Sega Master System / Game Gear: console, bus, mapper and cartridge. Combined
# with the Z80, VDP and PSG libraries above it forms the complete machine.
# ============================================================

add_library(mastersystem STATIC
    src/emulators/console/master_system/MasterSystem.cc
    src/emulators/bus/master_system_bus/MasterSystemBus.cc
    src/emulators/cartridge/sega_cartridge/SegaCartridge.cc
)

target_link_libraries(mastersystem
    PUBLIC
        emulator_options
        z80
        sega_vdp
        sega_psg
        nlohmann_json::nlohmann_json
)

# ============================================================
# Sega Mega Drive / Genesis: console, bus, cartridge and YM2612 FM chip.
# Combined with the 68000, Z80, VDP and PSG libraries it forms the complete
# machine.
# ============================================================

add_library(megadrive STATIC
    src/emulators/console/sega_mega_drive/SegaMegaDrive.cc
    src/emulators/audio/ym2612/YM2612.cc
    src/emulators/bus/megadrive_bus/MegaDriveBus.cc
    src/emulators/cartridge/megadrive_cartridge/MegaDriveCartridge.cc
)

target_link_libraries(megadrive
    PUBLIC
        emulator_options
        m68000
        z80
        megadrive_vdp
        sega_psg
        nlohmann_json::nlohmann_json
)

# ============================================================
# NES
# ============================================================

add_library(nes STATIC
    src/emulators/console/nes/Nes.cc
    src/emulators/bus/nes_bus/NesBus.cc
    src/emulators/ppu/PPU2C02/PPU2C02.cc
    src/emulators/audio/nes_apu/NesAPU.cc
    src/emulators/cartridge/nes_cartridge/NesCartridge.cc
    src/emulators/cartridge/nes_cartridge/mapper/Mapper000.cc
    src/emulators/cartridge/nes_cartridge/mapper/Mapper001.cc
    src/emulators/cartridge/nes_cartridge/mapper/Mapper002.cc
    src/emulators/cartridge/nes_cartridge/mapper/Mapper003.cc
    src/emulators/cartridge/nes_cartridge/mapper/Mapper004.cc
    src/emulators/cartridge/nes_cartridge/mapper/Mapper007.cc
    src/emulators/cartridge/nes_cartridge/mapper/Mapper066.cc
)

target_link_libraries(nes
    PUBLIC
        emulator_options
        cpu65
        nlohmann_json::nlohmann_json
)

# ============================================================
# Tests (native, optional): cmake -DBUILD_TESTS=ON
# See tests/README.md
# ============================================================

option(BUILD_TESTS "Build the test ROM runners and register the CTest suite" OFF)

if(BUILD_TESTS AND NOT EMSCRIPTEN)
    enable_testing()
    add_subdirectory(tests)
    add_executable(nds_console_core tests/nds/console.cc)
    target_link_libraries(nds_console_core PRIVATE nds)
    add_test(NAME nds.console COMMAND nds_console_core)
endif()

# ============================================================
# Main application
# ============================================================

if(EMSCRIPTEN)

    add_executable(emulators
        src/wasm/bindings.cc
        src/wasm/console_factory.cc
    )

    target_link_libraries(emulators
        PRIVATE
            emulator_options
            chip8
            atari2600
            gameboy
            gba
            mastersystem
            megadrive
            nes
            nds
    )

    target_link_options(emulators
        PRIVATE
            --bind
            -sMODULARIZE=1
            -sEXPORT_ES6=1
            -sALLOW_MEMORY_GROWTH=1
            -sSTACK_SIZE=2MB
            -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAPF32
    )

endif()

# Headless Nintendo DS boot diagnostic (native builds only).
if(NOT EMSCRIPTEN)
    add_executable(nds_diag tools/nds_diag.cc)
    target_link_libraries(nds_diag PRIVATE nds)
endif()

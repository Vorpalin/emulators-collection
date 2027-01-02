// Regression tests: hand-assembled programs running on the whole GBA bus
// without a BIOS image.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

#include "emulators/bus/gba_bus/GBABus.hh"
#include "emulators/ppu/gba_ppu/GBAPPU.hh"

namespace {
void require(bool condition, const char* message) {
  if (!condition) {
    std::cerr << "FAILED: " << message << '\n';
    std::exit(1);
  }
}

struct Machine {
  GBABus bus;
  explicit Machine(const std::vector<uint32_t>& program) {
    std::vector<uint8_t> rom;
    for (const uint32_t word : program)
      for (unsigned shift = 0; shift < 32; shift += 8)
        rom.push_back(static_cast<uint8_t>(word >> shift));
    require(bus.loadRom(rom.data(), rom.size()), "loads the program");
    GBABios::directBoot(bus.cpu());
  }
  explicit Machine(const std::vector<uint8_t>& rom, bool rawRom) {
    (void)rawRom;
    require(bus.loadRom(rom.data(), rom.size()), "loads the raw test ROM");
    GBABios::directBoot(bus.cpu());
  }
  void run(unsigned steps) {
    for (unsigned i = 0; i < steps; ++i) bus.step();
  }
};

void testBusAndCpuCycleCallback() {
  Machine m({0xE2800001u});  // add r0, r0, #1
  uint64_t observed = 0;
  m.bus.setCycleCallback([&observed](unsigned cycles) { observed += cycles; });
  m.bus.step();
  require(observed == m.bus.accessCycles() + m.bus.cpu().lastStepCycles(),
          "cycle observer receives each bus wait and CPU internal cycle");
  require(m.bus.cpu().reg(0) == 1u, "cycle-observed instruction executes");
}

void testMultiplyInternalCyclesReachScheduler() {
  Machine arm({0xE0000291u});  // mul r0, r1, r2
  arm.bus.cpu().setReg(1, 3u);
  arm.bus.cpu().setReg(2, 0x12345678u);
  uint64_t armObserved = 0;
  arm.bus.setCycleCallback(
      [&armObserved](unsigned cycles) { armObserved += cycles; });
  arm.bus.step();
  require(arm.bus.cpu().reg(0) == 0x369D0368u,
          "ARM multiply result remains unchanged by cycle scheduling");
  require(
      armObserved == arm.bus.accessCycles() + arm.bus.cpu().lastStepCycles(),
      "ARM multiply internal cycles are sent to the scheduler");

  Machine thumb(std::vector<uint8_t>{0x48u, 0x43u, 0x00u, 0x46u}, true);
  thumb.bus.cpu().setCpsr(thumb.bus.cpu().cpsr() | ARM7TDMI::kFlagT);
  thumb.bus.cpu().setReg(0, 3u);
  thumb.bus.cpu().setReg(1, 0x12345678u);
  uint64_t thumbObserved = 0;
  thumb.bus.setCycleCallback(
      [&thumbObserved](unsigned cycles) { thumbObserved += cycles; });
  thumb.bus.step();
  require(thumb.bus.cpu().reg(0) == 0x369D0368u,
          "Thumb multiply result remains unchanged by cycle scheduling");
  require(thumbObserved ==
              thumb.bus.accessCycles() + thumb.bus.cpu().lastStepCycles(),
          "Thumb multiply internal cycles are sent to the scheduler");
}

void testWordReadInterleavesItsTwoBusBeats() {
  GBABus bus;
  const std::vector<uint8_t> rom(4u, 0u);
  require(bus.loadRom(rom.data(), rom.size()), "loads bus timing test ROM");
  bus.write32(0x02000000u, 0x11223344u);
  unsigned callbacks = 0;
  bool mutating = false;
  bus.setCycleCallback([&](unsigned) {
    ++callbacks;
    if (callbacks == 2u && !mutating) {
      mutating = true;
      // The first halfword has already completed when this second-beat
      // callback runs. A DMA-like write cannot change its sampled value.
      bus.write16(0x02000000u, 0xBEEFu);
      mutating = false;
    }
  });
  const uint32_t value = bus.read32(0x02000000u);
  require(value == 0x11223344u,
          "32-bit reads sample the first halfword before the second beat");
  require(bus.read16(0x02000000u) == 0xBEEFu,
          "interleaved writes remain visible after the word read");
}

void testBranchToSequentialAddressFlushesPrefetch() {
  Machine branch({0xEAFFFFFFu,  // b to the next instruction (PC+8-4)
                  0xE2800001u,  // add r0, r0, #1
                  0xE2800002u});
  branch.bus.step();
  const uint64_t beforeTarget = branch.bus.accessCycles();
  branch.bus.step();
  const uint64_t targetFetchCycles = branch.bus.accessCycles() - beforeTarget;
  require(branch.bus.cpu().reg(0) == 1u,
          "branch-to-next executes the sequential-address target");
  require(targetFetchCycles == 6u,
          "branch-to-next still flushes and restarts non-sequential fetch");
}

void testExceptionReturnAddressUsesInstructionState() {
  Machine arm({0xE1A00000u});  // nop
  const uint32_t armPc = arm.bus.cpu().reg(ARM7TDMI::kPc);
  arm.bus.cpu().setCpsr(arm.bus.cpu().cpsr() & ~ARM7TDMI::kFlagI);
  arm.bus.cpu().setIrqLine(true);
  arm.bus.step();
  require(arm.bus.cpu().mode() == ARM7TDMI::Mode::kIrq,
          "ARM IRQ enters IRQ mode");
  require(arm.bus.cpu().reg(ARM7TDMI::kLr) == armPc + 8u,
          "ARM IRQ LR skips the next instruction using ARM pipeline offset");

  Machine thumb(std::vector<uint8_t>{0x00u, 0x46u, 0x00u, 0x46u}, true);
  const uint32_t thumbPc = thumb.bus.cpu().reg(ARM7TDMI::kPc);
  thumb.bus.cpu().setCpsr((thumb.bus.cpu().cpsr() | ARM7TDMI::kFlagT) &
                          ~ARM7TDMI::kFlagI);
  thumb.bus.cpu().setIrqLine(true);
  thumb.bus.step();
  require(thumb.bus.cpu().mode() == ARM7TDMI::Mode::kIrq,
          "Thumb IRQ enters IRQ mode");
  require(thumb.bus.cpu().reg(ARM7TDMI::kLr) == thumbPc + 4u,
          "Thumb IRQ LR uses the Thumb pipeline offset");

  Machine fiq({0xE1A00000u});
  const uint32_t fiqPc = fiq.bus.cpu().reg(ARM7TDMI::kPc);
  fiq.bus.cpu().setCpsr(fiq.bus.cpu().cpsr() & ~ARM7TDMI::kFlagF);
  fiq.bus.cpu().setFiqLine(true);
  fiq.bus.step();
  require(fiq.bus.cpu().mode() == ARM7TDMI::Mode::kFiq &&
              fiq.bus.cpu().reg(ARM7TDMI::kLr) == fiqPc + 8u,
          "ARM FIQ uses the ARM pipeline return offset");
}

void testControlFlowRestartsGamePakFetchTiming() {
  Machine branch({0xEA000000u,  // b to the instruction at +8
                  0xE2800001u,  // skipped: add r0, r0, #1
                  0xE2800002u,  // target: add r0, r0, #2
                  0xE2800004u});
  branch.bus.step();
  const uint64_t beforeTarget = branch.bus.accessCycles();
  branch.bus.step();
  const uint64_t targetFetchCycles = branch.bus.accessCycles() - beforeTarget;
  require(branch.bus.cpu().reg(0) == 2u,
          "taken branch executes its target instruction");
  require(targetFetchCycles == 6u,
          "taken branch restarts Game Pak fetch with non-sequential wait");

  Machine notTaken({0x0A000000u,  // beq, not taken while Z is clear
                    0xE2800001u,  // sequential add
                    0xE2800002u});
  notTaken.bus.step();
  const uint64_t beforeSequential = notTaken.bus.accessCycles();
  notTaken.bus.step();
  const uint64_t sequentialFetchCycles =
      notTaken.bus.accessCycles() - beforeSequential;
  require(notTaken.bus.cpu().reg(0) == 1u,
          "not-taken conditional branch executes the next instruction");
  require(sequentialFetchCycles == 4u,
          "not-taken conditional branch preserves sequential fetch timing");
}

void testDmaBreaksCpuSequentialBusHistory() {
  GBABus bus;
  const std::vector<uint8_t> rom(16u, 0u);
  require(bus.loadRom(rom.data(), rom.size()),
          "loads sequential wait-state ROM");
  const uint64_t before = bus.accessCycles();
  (void)bus.read16(0x08000000u);
  const uint64_t first = bus.accessCycles() - before;
  (void)bus.read16(0x08000002u);
  const uint64_t sequential = bus.accessCycles() - before - first;
  bus.invalidateSequentialAccess();
  (void)bus.read16(0x08000004u);
  const uint64_t restarted = bus.accessCycles() - before - first - sequential;
  require(first == 4u && sequential == 2u && restarted == 4u,
          "a bus-master handoff restarts game-pak timing as non-sequential");
}

void testGamePakWindowBoundariesPreserveWaitStateBank() {
  GBABus bus;
  const std::vector<uint8_t> rom(16u, 0u);
  require(bus.loadRom(rom.data(), rom.size()), "loads game-pak bank test ROM");
  const uint64_t before = bus.accessCycles();
  (void)bus.read16(0x08FFFFFEu);
  const uint64_t firstWs0 = bus.accessCycles() - before;
  (void)bus.read16(0x09000000u);
  const uint64_t nextWs0 = bus.accessCycles() - before - firstWs0;
  bus.invalidateSequentialAccess();
  (void)bus.read16(0x09FFFFFEu);
  const uint64_t restartedWs0 =
      bus.accessCycles() - before - firstWs0 - nextWs0;
  (void)bus.read16(0x0A000000u);
  const uint64_t firstWs1 =
      bus.accessCycles() - before - firstWs0 - nextWs0 - restartedWs0;
  require(
      firstWs0 == 4u && nextWs0 == 2u && restartedWs0 == 4u && firstWs1 == 4u,
      "adjacent ROM windows share sequential timing only within one wait-state "
      "bank");
}

void testPpuBusWriteBoundary() {
  GBABus bus;
  GBAPPU ppu(bus);
  bus.write16(0x05000000u, 0x001Fu);  // Red backdrop.
  uint64_t cycles = 0;
  unsigned renderedX = 0;
  bus.setCycleCallback([&](unsigned elapsed) {
    cycles += elapsed;
    const unsigned pixelEnd =
        static_cast<unsigned>(std::min<uint64_t>(240u, cycles / 4u));
    if (pixelEnd > renderedX) {
      ppu.renderSegment(0, renderedX, pixelEnd);
      renderedX = pixelEnd;
    }
  });
  bus.advanceInternalCycles(480u);
  bus.write16(0x05000000u, 0x03E0u);  // Palette change at pixel boundary 120.
  bus.advanceInternalCycles(4u * 240u - static_cast<unsigned>(cycles));
  const uint8_t* pixels = ppu.framebuffer();
  require(pixels[0] > 240u && pixels[1] == 0u,
          "pixels rendered before a bus write retain the previous palette");
  const std::size_t second = 120u * 4u;
  require(pixels[second] == 0u && pixels[second + 1u] > 240u,
          "pixels rendered after a bus write use the updated palette");
}

void testArmBx() {
  // add r0, pc, #1 ; bx r0 ; (Thumb) movs r1, #7
  Machine m({0xE28F0001u, 0xE12FFF10u, 0x00002107u});
  m.run(3);
  require(m.bus.cpu().thumbState(), "ARM BX enters Thumb state");
  require(m.bus.cpu().reg(1) == 7, "the Thumb target is executed");
}

void testThumbRegisterTransfers() {
  Machine m({0xE1A00000u});
  auto& cpu = m.bus.cpu();
  cpu.setCpsr(cpu.cpsr() | ARM7TDMI::kFlagT);
  cpu.setReg(1, 0x02000000u);
  cpu.setReg(2, 4);
  m.bus.write32(0x02000004u, 0xAABBCCDDu);
  cpu.setReg(0, 0x11223344u);
  cpu.executeThumbInstruction(0x5488u);  // strb r0, [r1, r2]
  require(m.bus.read32(0x02000004u) == 0xAABBCC44u, "STRB writes one byte");
  cpu.executeThumbInstruction(0x5288u);  // strh r0, [r1, r2]
  require(m.bus.read32(0x02000004u) == 0xAABB3344u, "STRH writes a halfword");
  cpu.executeThumbInstruction(0x5C8Bu);  // ldrb r3, [r1, r2]
  require(cpu.reg(3) == 0x44u, "LDRB reads one byte");
  cpu.executeThumbInstruction(0x5A8Bu);  // ldrh r3, [r1, r2]
  require(cpu.reg(3) == 0x3344u, "LDRH reads a halfword");
}

void testSoftwareInterruptDivide() {
  Machine m({0xEF060000u});  // swi 0x06
  m.bus.cpu().setReg(0, static_cast<uint32_t>(-7));
  m.bus.cpu().setReg(1, 2);
  m.run(1);
  require(m.bus.cpu().reg(0) == static_cast<uint32_t>(-3), "Div quotient");
  require(m.bus.cpu().reg(1) == static_cast<uint32_t>(-1), "Div remainder");
  require(m.bus.cpu().reg(3) == 3, "Div absolute quotient");
  require(m.bus.cpu().reg(ARM7TDMI::kPc) == 0x08000004u, "SWI returns");
}

void testVBlankIntrWait() {
  // swi 0x05 ; mov r4, #9 ; b .
  Machine m({0xEF050000u, 0xE3A04009u, 0xEAFFFFFEu});
  // IRQ handler in IWRAM: set the BIOS flag, acknowledge IF, return.
  const uint32_t handler[] = {
      0xE3A00301u,  // mov  r0, #0x04000000
      0xE3A01001u,  // mov  r1, #1
      0xE14010B8u,  // strh r1, [r0, #-8]
      0xE2800C02u,  // add  r0, r0, #0x200
      0xE1C010B2u,  // strh r1, [r0, #2]
      0xE12FFF1Eu,  // bx   lr
  };
  for (unsigned i = 0; i < 6; ++i)
    m.bus.write32(0x03000000u + i * 4, handler[i]);
  m.bus.write32(0x03007FFCu, 0x03000000u);
  m.bus.write16(0x04000200u, 1);
  m.run(8);
  require(m.bus.cpuHalted(), "VBlankIntrWait halts the CPU");
  m.bus.requestInterrupt(1);
  m.run(20);
  require(!m.bus.cpuHalted(), "the interrupt wakes the CPU");
  require(m.bus.cpu().reg(4) == 9, "execution resumes after the SWI");
  require(m.bus.cpu().mode() == ARM7TDMI::Mode::kSystem, "IRQ mode is left");
}

void testBiosHuffman() {
  Machine m({0xEF130000u});
  constexpr uint32_t source = 0x02000100u;
  constexpr uint32_t destination = 0x02000200u;
  m.bus.cpu().setReg(0, source);
  m.bus.cpu().setReg(1, destination);
  m.bus.write32(source, (4u << 8u) | (2u << 4u) | 8u);
  m.bus.write8(source + 4u, 1u);     // Three-byte tree.
  m.bus.write8(source + 5u, 0xC0u);  // Both children are leaves.
  m.bus.write8(source + 6u, 0x41u);
  m.bus.write8(source + 7u, 0x42u);
  m.bus.write32(source + 8u, 0x30000000u);  // A A B B, MSB first.
  m.run(1);
  require(m.bus.read32(destination) == 0x42424141u,
          "Huffman decodes 8-bit symbols into little-endian output");
}

void testBiosDifferentialFilters() {
  Machine m({0xEF160000u, 0xEF170000u, 0xEF180000u});
  constexpr uint32_t source = 0x02000100u;
  constexpr uint32_t destination = 0x02000200u;

  m.bus.cpu().setReg(0, source);
  m.bus.cpu().setReg(1, destination);
  m.bus.write32(source, (3u << 8u) | 0x16u);
  m.bus.write8(source + 4u, 1u);
  m.bus.write8(source + 5u, 2u);
  m.bus.write8(source + 6u, 0xFFu);
  m.run(1);
  require(m.bus.read8(destination) == 1u &&
              m.bus.read8(destination + 1u) == 3u &&
              m.bus.read8(destination + 2u) == 2u,
          "Diff8 WRAM accumulates byte deltas");

  m.bus.cpu().setReg(0, source);
  m.bus.cpu().setReg(1, destination + 0x20u);
  m.bus.write32(source, (3u << 8u) | 0x17u);
  m.bus.write8(source + 4u, 1u);
  m.bus.write8(source + 5u, 2u);
  m.bus.write8(source + 6u, 0xFFu);
  m.run(1);
  require(m.bus.read16(destination + 0x20u) == 1u &&
              m.bus.read16(destination + 0x22u) == 3u &&
              m.bus.read16(destination + 0x24u) == 2u,
          "Diff8 VRAM writes accumulated bytes as halfwords");

  m.bus.cpu().setReg(0, source);
  m.bus.cpu().setReg(1, destination + 0x40u);
  m.bus.write32(source, (4u << 8u) | 0x18u);
  m.bus.write16(source + 4u, 0x0100u);
  m.bus.write16(source + 6u, 0x0002u);
  m.bus.write16(source + 8u, 0xFFFEu);
  m.bus.write16(source + 10u, 0x0001u);
  m.run(1);
  require(m.bus.read16(destination + 0x40u) == 0x0100u &&
              m.bus.read16(destination + 0x42u) == 0x0102u &&
              m.bus.read16(destination + 0x44u) == 0x0100u &&
              m.bus.read16(destination + 0x46u) == 0x0101u,
          "Diff16 accumulates halfword deltas");
}

void testBiosSoundHelpers() {
  Machine m({0xEF1F0000u, 0xEF1F0000u, 0xEF190000u, 0xEF190000u});
  constexpr uint32_t waveData = 0x02000100u;
  m.bus.write32(waveData + 4u, 44000u);
  m.bus.cpu().setReg(0, waveData);
  m.bus.cpu().setReg(1, 180u);
  m.bus.cpu().setReg(2, 0u);
  m.run(1);
  require(m.bus.cpu().reg(0) == 44000u,
          "MidiKey2Freq returns the base frequency at key 180");
  m.bus.cpu().setReg(0, waveData);
  m.bus.cpu().setReg(1, 192u);
  m.bus.cpu().setReg(2, 0u);
  m.run(1);
  require(m.bus.cpu().reg(0) == 88000u,
          "MidiKey2Freq doubles frequency one octave above key 180");
  m.bus.cpu().setReg(0, 1u);
  m.run(1);
  require(m.bus.read16(0x04000088u) == 0x0200u,
          "SoundBias selects the 0x200 bias for a nonzero argument");
  m.bus.cpu().setReg(0, 0u);
  m.run(1);
  require(m.bus.read16(0x04000088u) == 0u,
          "SoundBias selects zero for a zero argument");
}

void testBiosSoundDriverInitAndVSync() {
  Machine m({0xEF1A0000u, 0xEF1D0000u, 0xEF1B0000u, 0xEF1E0000u, 0xEF1E0000u});
  constexpr uint32_t soundArea = 0x02001000u;
  m.bus.cpu().setReg(0, soundArea);
  m.run(1);
  require(m.bus.read32(0x03007FF0u) == soundArea,
          "SoundDriverInit stores the global SoundArea pointer");
  require(m.bus.read32(soundArea) == 0x68736D53u,
          "SoundDriverInit marks the work area as initialized");
  require(
      m.bus.read8(soundArea + 6u) == 8u && m.bus.read8(soundArea + 7u) == 15u,
      "SoundDriverInit installs default voice count and master volume");
  require((m.bus.read16(0x04000084u) & 0x80u) != 0,
          "SoundDriverInit enables the sound master");
  m.run(1);
  require(m.bus.read16(0x040000C6u) == 0xB640u &&
              m.bus.read16(0x040000D2u) == 0xB640u,
          "SoundDriverVSync enables FIFO A/B DMA channels");

  for (unsigned channel = 0; channel < 12u; ++channel)
    m.bus.write8(soundArea + 0x50u + channel * 0x40u, 0x80u);
  m.bus.cpu().setReg(0, 3u << 8u);
  m.run(1);
  require(m.bus.read8(soundArea + 6u) == 3u,
          "SoundDriverMode updates the active PCM voice limit");
  for (unsigned channel = 0; channel < 12u; ++channel)
    require(m.bus.read8(soundArea + 0x50u + channel * 0x40u) == 0u,
            "SoundDriverMode clears all software PCM voices");

  for (unsigned channel = 0; channel < 12u; ++channel)
    m.bus.write8(soundArea + 0x50u + channel * 0x40u, 0x80u);
  m.run(1);
  for (unsigned channel = 0; channel < 12u; ++channel)
    require(m.bus.read8(soundArea + 0x50u + channel * 0x40u) == 0u,
            "SoundChannelClear stops all software PCM voices");

  m.bus.write32(0x03007FF0u, 0x01000000u);
  m.bus.write16(0x040000C6u, 0x1234u);
  m.run(1);
  require(m.bus.read16(0x040000C6u) == 0x1234u,
          "SoundChannelClear ignores an invalid SoundArea pointer");
}

void testMusicPlayerLifecycle() {
  Machine m({0xEF200000u, 0xEF210000u, 0xEF220000u, 0xEF230000u, 0xEF240000u});
  constexpr uint32_t player = 0x02001000u;
  constexpr uint32_t tracks = 0x02001100u;
  constexpr uint32_t song = 0x02002000u;
  constexpr uint32_t track0Data = 0x02003000u;
  constexpr uint32_t track1Data = 0x02003100u;
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, tracks);
  m.bus.cpu().setReg(2, 2u);
  m.run(1);
  require(m.bus.read32(player + 0x34u) == 0x68736D53u,
          "MusicPlayerOpen installs the player identity");
  require(
      m.bus.read8(player + 8u) == 2u && m.bus.read32(player + 0x2Cu) == tracks,
      "MusicPlayerOpen stores track count and array");
  m.bus.write8(song, 2u);
  m.bus.write8(song + 2u, 7u);
  m.bus.write32(song + 4u, 0x02004000u);
  m.bus.write32(song + 8u, track0Data);
  m.bus.write32(song + 12u, track1Data);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, song);
  m.run(1);
  require(m.bus.read32(player) == song && m.bus.read8(tracks) == 0xC0u &&
              m.bus.read32(tracks + 0x40u) == track0Data &&
              m.bus.read32(tracks + 0x50u) == 0xC0u &&
              m.bus.read32(tracks + 0x90u) == track1Data,
          "MusicPlayerStart activates tracks and installs command pointers");
  constexpr uint32_t lowerPrioritySong = 0x02002100u;
  m.bus.write8(lowerPrioritySong, 1u);
  m.bus.write8(lowerPrioritySong + 2u, 3u);
  m.bus.write32(lowerPrioritySong + 4u, 0x02004000u);
  m.bus.write32(lowerPrioritySong + 8u, track0Data);
  m.bus.write8(player + 0x0Bu, 1u);
  // Re-execute MusicPlayerStart (SWI 0x21) to test priority arbitration;
  // the following instruction in this fixture is MusicPlayerStop (0x22).
  m.bus.cpu().setReg(ARM7TDMI::kPc, 0x08000004u);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, lowerPrioritySong);
  m.run(1);
  require(m.bus.read32(player) == song,
          "MPlay refuses to replace an active higher-priority song");
  m.bus.cpu().setReg(0, player);
  m.run(1);
  require((m.bus.read32(player + 4u) & 0x80000000u) != 0,
          "MusicPlayerStop sets the MPlay pause flag");
  require(m.bus.read8(tracks) == 0xC0u && m.bus.read8(tracks + 0x50u) == 0xC0u,
          "MusicPlayerStop preserves track flags for resume");
  m.bus.cpu().setReg(0, player);
  m.run(1);
  require((m.bus.read32(player + 4u) & 0x80000000u) == 0,
          "MusicPlayerContinue clears the MPlay pause flag");
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, 3u);
  m.run(1);
  require(m.bus.read16(player + 0x24u) == 3u &&
              m.bus.read16(player + 0x26u) == 3u &&
              m.bus.read16(player + 0x28u) == 0x100u,
          "MusicPlayerFadeOut seeds fade interval, counter and level");

  // Invalid player/song/track pointers must be ignored rather than allowing
  // lifecycle SWIs to write through arbitrary addresses.
  m.bus.cpu().setReg(0, 0x01000000u);
  m.bus.cpu().setReg(1, 0x01001000u);
  m.run(1);
  m.bus.cpu().setReg(0, 0x01000000u);
  m.run(1);
  m.bus.cpu().setReg(0, 0x01000000u);
  m.run(1);
  m.bus.cpu().setReg(0, 0x01000000u);
  m.bus.cpu().setReg(1, 8u);
  m.run(1);

  m.bus.write32(player + 0x2Cu, 0x01000000u);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, song);
  m.run(1);
  require(m.bus.read32(player) == song,
          "MusicPlayerStart rejects an invalid track array safely");
}

void testBiosSoundDriverMainMixesPcm() {
  Machine m({0xEF1A0000u, 0xEF1C0000u, 0xEF1C0000u});
  constexpr uint32_t area = 0x02001000u;
  constexpr uint32_t wave = 0x02002000u;
  constexpr uint32_t data = wave + 0x10u;
  m.bus.cpu().setReg(0, area);
  m.run(1);
  // Four signed 8-bit PCM samples at the configured default rate.
  m.bus.write16(wave + 0u, 0u);
  m.bus.write16(wave + 2u, 0u);
  m.bus.write32(wave + 4u, 13379u << 10u);
  m.bus.write32(wave + 8u, 0u);
  m.bus.write32(wave + 12u, 4u);
  m.bus.write8(data + 0u, 64u);
  m.bus.write8(data + 1u, 32u);
  m.bus.write8(data + 2u, 0xC0u);
  m.bus.write8(data + 3u, 0xE0u);
  const uint32_t voice = area + 0x50u;
  m.bus.write8(voice, 0x80u);
  m.bus.write8(voice + 2u, 255u);
  m.bus.write8(voice + 3u, 0u);
  m.bus.write8(voice + 4u, 255u);
  m.bus.write8(voice + 5u, 128u);
  m.bus.write8(voice + 6u, 0u);
  m.bus.write8(voice + 7u, 128u);
  m.bus.write32(voice + 0x18u, 0u);
  m.bus.write32(voice + 0x1Cu, 0u);
  m.bus.write32(voice + 0x20u, 13379u);
  m.bus.write32(voice + 0x24u, wave);
  m.bus.write32(voice + 0x28u, data);
  m.bus.cpu().setReg(0, 0u);
  m.run(1);
  require(m.bus.read32(area) == 0x68736D53u,
          "SoundDriverMain releases its SoundArea lock");
  require(m.bus.read8(area + 0x350u) != 0u && m.bus.read8(area + 0x980u) == 0u,
          "SoundDriverMain routes right-only PCM to the right DMA buffer");
  require(m.bus.read8(voice) == 0u,
          "SoundDriverMain retires a one-shot voice at sample end");

  m.bus.write8(voice, 0x80u);
  m.bus.write8(wave + 3u, 0xC0u);  // M4A WAVE_DATA_FLAG_LOOP
  m.bus.write8(voice + 2u, 0u);
  m.bus.write8(voice + 3u, 255u);
  m.bus.write8(voice + 9u, 0u);
  m.bus.write32(voice + 0x18u, 0u);
  m.bus.write32(voice + 0x1Cu, 0u);
  m.bus.write32(voice + 0x20u, 13379u);
  m.bus.write32(voice + 0x24u, wave);
  m.bus.write32(voice + 0x28u, data);
  m.run(1);
  require(m.bus.read8(area + 0x350u) == 0u && m.bus.read8(area + 0x980u) != 0u,
          "SoundDriverMain routes left-only PCM to the left DMA buffer");
  require((m.bus.read8(voice) & 0xD7u) != 0u,
          "SoundDriverMain loops samples when WaveData has the M4A loop flag");
}

void testMusicPlayerSequenceCommands() {
  Machine m({0xEF1A0000u, 0xEF200000u, 0xEF210000u, 0xEF1C0000u, 0xEF1C0000u,
             0xEF1C0000u, 0xEF1C0000u});
  constexpr uint32_t area = 0x02001000u;
  constexpr uint32_t player = 0x02002000u;
  constexpr uint32_t tracks = 0x02002100u;
  constexpr uint32_t song = 0x02003000u;
  constexpr uint32_t sequence = 0x02004000u;
  m.bus.cpu().setReg(0, area);
  m.run(1);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, tracks);
  m.bus.cpu().setReg(2, 1u);
  m.run(1);
  m.bus.write8(song, 1u);
  m.bus.write8(song + 2u, 5u);
  m.bus.write32(song + 4u, 0u);
  m.bus.write32(song + 8u, sequence);
  m.bus.write8(sequence + 0u, 0xBEu);
  m.bus.write8(sequence + 1u, 0x60u);
  m.bus.write8(sequence + 2u, 0xBFu);
  m.bus.write8(sequence + 3u, 0x40u);
  m.bus.write8(sequence + 4u, 0xBBu);
  m.bus.write8(sequence + 5u, 0x60u);
  m.bus.write8(sequence + 6u, 0x81u);
  m.bus.write8(sequence + 7u, 0xB1u);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, song);
  m.run(1);
  m.run(1);
  require(m.bus.read8(tracks + 0x12u) == 0x60u &&
              static_cast<int8_t>(m.bus.read8(tracks + 0x14u)) == 0,
          "MPlay applies volume and pan sequence commands");
  require(m.bus.read32(tracks + 0x40u) == sequence + 7u,
          "MPlay advances the command pointer through control events");
  m.run(1);
  m.run(1);
  require(m.bus.read8(tracks) == 0u,
          "MPlay FINE ends the track after its wait expires");
}

void testMusicPlayerCreatesPcmVoice() {
  Machine m({0xEF1A0000u, 0xEF200000u, 0xEF210000u, 0xEF1C0000u, 0xEF1C0000u,
             0xEF210000u, 0xEF1C0000u, 0xEF1C0000u, 0xEF210000u, 0xEF1C0000u});
  constexpr uint32_t area = 0x02001000u;
  constexpr uint32_t player = 0x02002000u;
  constexpr uint32_t tracks = 0x02002100u;
  constexpr uint32_t song = 0x02003000u;
  constexpr uint32_t tone = 0x02003100u;
  constexpr uint32_t wave = 0x02003200u;
  constexpr uint32_t sequence = 0x02004000u;
  m.bus.cpu().setReg(0, area);
  m.run(1);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, tracks);
  m.bus.cpu().setReg(2, 1u);
  m.run(1);
  m.bus.write8(song, 1u);
  m.bus.write8(song + 2u, 4u);
  m.bus.write32(song + 4u, tone);
  m.bus.write32(song + 8u, sequence);
  m.bus.write8(tone, 0u);
  m.bus.write8(tone + 1u, 60u);
  m.bus.write8(tone + 2u, 0u);
  m.bus.write8(tone + 3u, 0u);
  m.bus.write32(tone + 4u, wave);
  m.bus.write8(tone + 8u, 4u);
  m.bus.write8(tone + 9u, 2u);
  m.bus.write8(tone + 10u, 8u);
  m.bus.write8(tone + 11u, 4u);
  m.bus.write32(wave + 4u, 13379u << 10u);
  m.bus.write32(wave + 8u, 0u);
  m.bus.write32(wave + 12u, 40000u);
  m.bus.write8(wave + 16u, 64u);
  m.bus.write8(wave + 17u, 32u);
  m.bus.write8(wave + 18u, 0xC0u);
  m.bus.write8(wave + 19u, 0xE0u);
  m.bus.write8(sequence + 0u, 0xBDu);
  m.bus.write8(sequence + 1u, 0u);
  m.bus.write8(sequence + 2u, 0xBEu);
  m.bus.write8(sequence + 3u, 127u);
  m.bus.write8(sequence + 4u, 0xBFu);
  m.bus.write8(sequence + 5u, 64u);
  m.bus.write8(sequence + 6u, 0xD0u);
  m.bus.write8(sequence + 7u, 60u);
  m.bus.write8(sequence + 8u, 127u);
  m.bus.write8(sequence + 9u, 0x81u);
  m.bus.write8(sequence + 10u, 0xB1u);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, song);
  m.run(1);
  m.run(1);
  const uint32_t channel = area + 0x50u;
  require((m.bus.read8(channel) & 0xD7u) != 0u,
          "MPlay note command allocates an active PCM channel");
  require(m.bus.read8(channel + 0x11u) == 60u &&
              m.bus.read32(channel + 0x24u) == wave,
          "MPlay note carries its key and selected WaveData into the channel");
  require(m.bus.read32(channel + 0x20u) == 13379u,
          "MPlay uses the reference MIDI scale table for note frequency");
  m.run(1);
  require((m.bus.read8(channel) & 0xD7u) == 0u ||
              (m.bus.read8(channel) & 0x40u) != 0u,
          "MPlay note gate enters or completes the release phase");

  // TIE starts a voice without a timed gate. EOT for the same key releases it.
  m.bus.write8(sequence + 0u, 0xBDu);
  m.bus.write8(sequence + 1u, 0u);
  m.bus.write8(sequence + 2u, 0xBEu);
  m.bus.write8(sequence + 3u, 127u);
  m.bus.write8(sequence + 4u, 0xBFu);
  m.bus.write8(sequence + 5u, 64u);
  m.bus.write8(sequence + 6u, 0xCFu);
  m.bus.write8(sequence + 7u, 62u);
  m.bus.write8(sequence + 8u, 100u);
  m.bus.write8(sequence + 9u, 0x81u);
  m.bus.write8(sequence + 10u, 0xCEu);
  m.bus.write8(sequence + 11u, 62u);
  m.bus.write8(sequence + 12u, 0xB1u);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, song);
  m.run(1);
  m.run(1);
  require((m.bus.read8(channel) & 0xD7u) != 0u &&
              m.bus.read8(channel + 0x10u) == 0u &&
              m.bus.read8(channel + 0x11u) == 62u,
          "MPlay TIE holds a note without starting a timed gate");
  m.run(1);
  require((m.bus.read8(channel) & 0xD7u) == 0u ||
              (m.bus.read8(channel) & 0x40u) != 0u,
          "MPlay EOT releases the matching tied note");

  // A second note may omit its status byte and reuse the previous TIE opcode.
  m.bus.write8(sequence + 0u, 0xBDu);
  m.bus.write8(sequence + 1u, 0u);
  m.bus.write8(sequence + 2u, 0xBEu);
  m.bus.write8(sequence + 3u, 127u);
  m.bus.write8(sequence + 4u, 0xBFu);
  m.bus.write8(sequence + 5u, 64u);
  m.bus.write8(sequence + 6u, 0xCFu);
  m.bus.write8(sequence + 7u, 62u);
  m.bus.write8(sequence + 8u, 100u);
  m.bus.write8(sequence + 9u, 61u);
  m.bus.write8(sequence + 10u, 90u);
  m.bus.write8(sequence + 11u, 0x81u);
  m.bus.write8(sequence + 12u, 0xB1u);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, song);
  m.run(1);
  m.run(1);
  const uint32_t runningChannel = m.bus.read32(tracks + 0x20u);
  require(runningChannel >= area + 0x50u &&
              runningChannel < area + 0x50u + 12u * 0x40u &&
              m.bus.read8(runningChannel + 0x11u) == 61u,
          "MPlay reuses the running TIE status for subsequent key data");
}

void testBiosPcmAdsrStages() {
  Machine m({0xEF1A0000u, 0xEF1C0000u, 0xEF1C0000u, 0xEF1C0000u, 0xEF1C0000u,
             0xEF1C0000u, 0xEF1C0000u});
  constexpr uint32_t area = 0x02001000u;
  constexpr uint32_t wave = 0x02002000u;
  constexpr uint32_t data = wave + 0x10u;
  m.bus.cpu().setReg(0, area);
  m.run(1);
  m.bus.write16(wave + 2u, 0u);  // One-shot WaveData flags.
  m.bus.write32(wave + 4u, 13379u);
  m.bus.write32(wave + 8u, 0u);
  m.bus.write32(wave + 12u, 40000u);
  for (uint32_t i = 0; i < 40000u; ++i) m.bus.write8(data + i, 32u);
  const uint32_t voice = area + 0x50u;
  m.bus.write8(voice, 0x80u);       // M4A START; SoundMain enters ATTACK.
  m.bus.write8(voice + 2u, 255u);   // Right volume.
  m.bus.write8(voice + 3u, 255u);   // Left volume.
  m.bus.write8(voice + 4u, 255u);   // Instant attack.
  m.bus.write8(voice + 5u, 128u);   // Exponential decay.
  m.bus.write8(voice + 6u, 32u);    // Sustain level.
  m.bus.write8(voice + 7u, 128u);   // Exponential release.
  m.bus.write8(voice + 0x0Cu, 0u);  // No pseudo echo.
  m.bus.write8(voice + 0x0Du, 0u);
  m.bus.write32(voice + 0x18u, 0u);  // Initial sample offset.
  m.bus.write32(voice + 0x1Cu, 0u);  // 23-bit fractional phase.
  m.bus.write32(voice + 0x20u, 13379u);
  m.bus.write32(voice + 0x24u, wave);
  m.bus.write32(voice + 0x28u, data);  // Current sample pointer.
  m.run(1);
  require(m.bus.read8(voice + 9u) == 255u && (m.bus.read8(voice) & 3u) == 2u,
          "M4A attack adds the ToneData attack rate and enters decay");
  require(
      m.bus.read8(voice + 0x0Au) > 250u && m.bus.read8(voice + 0x0Bu) > 250u,
      "M4A stores master-scaled stereo envelope gains in ABI fields");
  m.run(1);
  require(m.bus.read8(voice + 9u) == 127u && (m.bus.read8(voice) & 3u) == 2u,
          "M4A decay multiplies the envelope by the decay factor");
  m.run(1);
  require(m.bus.read8(voice + 9u) == 63u,
          "M4A decay continues exponentially between driver blocks");
  m.run(1);
  require(m.bus.read8(voice + 9u) == 32u && (m.bus.read8(voice) & 3u) == 1u,
          "M4A decay clamps to the sustain level");
  m.bus.write8(voice, static_cast<uint8_t>(m.bus.read8(voice) | 0x40u));
  m.run(1);
  require(m.bus.read8(voice + 9u) == 16u && (m.bus.read8(voice) & 0x40u) != 0u,
          "M4A stop applies the multiplicative release curve");
  m.run(1);
  require(m.bus.read8(voice + 9u) == 8u,
          "M4A release continues from the current envelope level");
}

void testMusicPlayerReadsSongDataFromRom() {
  std::vector<uint8_t> rom(0x12000u, 0u);
  const auto put8 = [&rom](uint32_t address, uint8_t value) {
    rom[address - 0x08000000u] = value;
  };
  const auto put32 = [&put8](uint32_t address, uint32_t value) {
    for (unsigned i = 0; i < 4u; ++i)
      put8(address + i, static_cast<uint8_t>(value >> (i * 8u)));
  };
  const uint32_t program[] = {0xEF1A0000u, 0xEF200000u, 0xEF210000u,
                              0xEF1C0000u};
  for (unsigned i = 0; i < 4u; ++i) put32(0x08000000u + i * 4u, program[i]);

  constexpr uint32_t song = 0x08001000u;
  constexpr uint32_t sequence = 0x08001100u;
  constexpr uint32_t tones = 0x08001200u;
  constexpr uint32_t wave = 0x08001300u;
  put8(song, 1u);
  put8(song + 2u, 4u);
  put32(song + 4u, tones);
  put32(song + 8u, sequence);
  const uint8_t commands[] = {0xBDu, 0u,  0xBEu, 127u,  0xBFu, 64u,
                              0xD0u, 60u, 127u,  0x81u, 0xB1u};
  for (unsigned i = 0; i < sizeof(commands); ++i)
    put8(sequence + i, commands[i]);
  put8(tones, 0u);
  put8(tones + 1u, 60u);
  put32(tones + 4u, wave);
  put8(tones + 8u, 4u);
  put8(tones + 9u, 2u);
  put8(tones + 10u, 8u);
  put8(tones + 11u, 4u);
  put32(wave + 4u, 13379u << 10u);
  put32(wave + 12u, 40000u);

  Machine m(rom, true);
  constexpr uint32_t area = 0x02001000u;
  constexpr uint32_t player = 0x02002000u;
  constexpr uint32_t tracks = 0x02003000u;
  m.bus.cpu().setReg(0, area);
  m.run(1);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, tracks);
  m.bus.cpu().setReg(2, 1u);
  m.run(1);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, song);
  m.run(1);
  m.run(1);
  const uint32_t channel = area + 0x50u;
  require((m.bus.read8(channel) & 0xD7u) != 0u,
          "MPlay reads sequence and tone data stored in cartridge ROM");
  require(m.bus.read32(channel + 0x24u) == wave &&
              m.bus.read32(channel + 0x20u) == 13379u,
          "MPlay resolves ROM WaveData and computes its pitch");
}

void testMusicPlayerExtendedToneCommands() {
  Machine m({0xEF1A0000u, 0xEF200000u, 0xEF210000u, 0xEF1C0000u});
  constexpr uint32_t area = 0x02001000u;
  constexpr uint32_t player = 0x02002000u;
  constexpr uint32_t tracks = 0x02002100u;
  constexpr uint32_t song = 0x02003000u;
  constexpr uint32_t sequence = 0x02004000u;
  m.bus.cpu().setReg(0, area);
  m.run(1);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, tracks);
  m.bus.cpu().setReg(2, 1u);
  m.run(1);
  m.bus.write8(song, 1u);
  m.bus.write8(song + 2u, 5u);
  m.bus.write32(song + 4u, 0u);
  m.bus.write32(song + 8u, sequence);
  const uint8_t commands[] = {0xCDu, 0x04u, 11u,           // XATTA
                              0xCDu, 0x05u, 12u,           // XDECA
                              0xCDu, 0x06u, 13u,           // XSUST
                              0xCDu, 0x07u, 14u,           // XRELE
                              0xCDu, 0x0Au, 15u,           // XLENG
                              0xCDu, 0x0Bu, 16u,           // XSWEE
                              0xB9u, 0u,    3u,    0x55u,  // MEMACC set
                              0xB9u, 1u,    3u,    5u,     // MEMACC add
                              0xB9u, 2u,    3u,    1u,     // MEMACC subtract
                              0xCCu, 8u,    0xA5u,         // PORT
                              0xB1u};
  for (unsigned i = 0; i < sizeof(commands); ++i)
    m.bus.write8(sequence + i, commands[i]);
  m.bus.cpu().setReg(0, player);
  m.bus.cpu().setReg(1, song);
  m.run(1);
  m.run(1);
  require(m.bus.read8(tracks + 0x2Cu) == 11u &&
              m.bus.read8(tracks + 0x2Du) == 12u &&
              m.bus.read8(tracks + 0x2Eu) == 13u &&
              m.bus.read8(tracks + 0x2Fu) == 14u,
          "MPlay XCMD writes the complete ToneData ADSR envelope");
  require(
      m.bus.read8(tracks + 0x26u) == 15u && m.bus.read8(tracks + 0x27u) == 16u,
      "MPlay XCMD writes ToneData length and sweep fields");
  require(m.bus.read8(area + 0x43u) == 0x59u,
          "MPlay MEMACC performs bounded set, add, and subtract operations");
  require(m.bus.read8(0x04000068u) == 0xA5u,
          "MPlay PORT writes a byte to the selected sound register");
}

void testPpuSegmentedRegisterWrites() {
  GBABus bus;
  GBAPPU ppu(bus);
  bus.write16(0x05000000u, 0x001Fu);  // Red backdrop.
  ppu.renderSegment(0, 0, 120);
  bus.write16(0x05000000u, 0x03E0u);  // Green backdrop mid-scanline.
  ppu.renderSegment(0, 120, 240);
  const uint8_t* pixels = ppu.framebuffer();
  require(pixels[0] > 240u && pixels[1] == 0u && pixels[2] == 0u,
          "PPU keeps pixels rendered before a mid-scanline register change");
  const std::size_t second = 120u * 4u;
  require(pixels[second] == 0u && pixels[second + 1u] > 240u &&
              pixels[second + 2u] == 0u,
          "PPU applies a mid-scanline register change to later pixels");
}

void testDisplayStatus() {
  GBABus bus;
  bus.setDisplayStatus(160, 1);
  require(bus.read16(0x04000006u) == 160, "VCOUNT is visible to the CPU");
  require((bus.read16(0x04000004u) & 7u) == 1, "VBlank flag is visible");
  bus.write16(0x04000006u, 0);
  require(bus.read16(0x04000006u) == 160, "VCOUNT is read-only");
}
// Behaviours first caught by jsmolka's gba-tests.
void testArmHardwareQuirks() {
  Machine m({0xE1A00000u});
  auto& cpu = m.bus.cpu();
  cpu.setReg(0, 3);
  cpu.setReg(1, 5);
  cpu.setReg(4, 1);
  cpu.executeArmInstruction(0xE0240194u);  // mla r4, r4, r1, r0
  require(cpu.mode() == ARM7TDMI::Mode::kUndefined &&
              cpu.reg(ARM7TDMI::kPc) == 0x04u,
          "MLA rejects the architecturally prohibited Rd == Rm alias");
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));

  cpu.setReg(2, 0x02000000u);
  cpu.executeArmInstruction(0xE8B20000u);  // ldmia r2!, {}
  require(cpu.reg(2) == 0x02000040u, "an empty list moves the base by 0x40");

  m.bus.write16(0x02000100u, 0x1234u);
  cpu.setReg(2, 0x02000101u);
  cpu.setReg(3, 0xA5A5A5A5u);
  cpu.executeArmInstruction(0xE1D230B0u);  // ldrh r3, [r2]
  require(cpu.mode() == ARM7TDMI::Mode::kUndefined &&
              cpu.reg(ARM7TDMI::kPc) == 0x04u &&
              cpu.reg(3) == 0xA5A5A5A5u,
          "an odd-address ARM LDRH takes the deterministic Undefined path");
}

void testCartridgeRamBus() {
  GBABus bus;
  const uint8_t rom[4] = {};
  require(bus.loadRom(rom, sizeof(rom), GBABus::SaveType::kSram), "loads SRAM");
  bus.write32(0x0E000001u, 0xAABBCCDDu);
  require(bus.read8(0x0E000001u) == 0xCCu, "a word write stores one lane");
  require(bus.read16(0x0E000001u) == 0xCCCCu, "halfword reads repeat a byte");
  require(bus.read8(0x0F000001u) == 0xCCu, "cartridge RAM is mirrored");
}
}  // namespace

// A menu highlight darkens everything except the window on the selection.
void testWindowDisablesColorEffects() {
  GBABus bus;
  GBAPPU ppu(bus);
  bus.write16(0x05000000u, 0x7FFFu);            // White backdrop.
  bus.write16(0x04000000u, 0x2000u);            // WIN0 enabled.
  bus.write16(0x04000040u, (10u << 8u) | 20u);  // x in [10, 20)
  bus.write16(0x04000044u, 160u);               // every visible line
  bus.write16(0x04000048u, 0x001Fu);            // Inside: layers, no effects.
  bus.write16(0x0400004Au, 0x003Fu);            // Outside: layers and effects.
  bus.write16(0x04000050u, 0x00E0u);            // Darken the backdrop.
  bus.write16(0x04000054u, 8u);
  ppu.renderScanline(0);
  if (ppu.framebuffer()[15 * 4] != 0xFF || ppu.framebuffer()[0] >= 0xFF) {
    std::cerr << "FAILED: window must disable colour effects inside\n";
    std::exit(1);
  }
}

int main() {
  testWindowDisablesColorEffects();
  testPpuSegmentedRegisterWrites();
  testBusAndCpuCycleCallback();
  testMultiplyInternalCyclesReachScheduler();
  testWordReadInterleavesItsTwoBusBeats();
  testBranchToSequentialAddressFlushesPrefetch();
  testExceptionReturnAddressUsesInstructionState();
  testControlFlowRestartsGamePakFetchTiming();
  testDmaBreaksCpuSequentialBusHistory();
  testGamePakWindowBoundariesPreserveWaitStateBank();
  testPpuBusWriteBoundary();
  testArmBx();
  testThumbRegisterTransfers();
  testSoftwareInterruptDivide();
  testVBlankIntrWait();
  testDisplayStatus();
  testArmHardwareQuirks();
  testCartridgeRamBus();
  testMusicPlayerLifecycle();
  testMusicPlayerSequenceCommands();
  testMusicPlayerCreatesPcmVoice();
  testMusicPlayerReadsSongDataFromRom();
  testMusicPlayerExtendedToneCommands();
  testBiosHuffman();
  testBiosDifferentialFilters();
  testBiosSoundHelpers();
  testBiosSoundDriverInitAndVSync();
  testBiosSoundDriverMainMixesPcm();
  testBiosPcmAdsrStages();
  return 0;
}

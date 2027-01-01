#include "emulators/audio/nds_apu/NDSAPU.hh"
#include "emulators/bus/nds_bus/NDSBus.hh"

#include <cassert>
#include <cstdint>
#include <vector>

int main() {
  NDSBus bus;
  NDSAPU apu;
  std::vector<float> audio;

  // Four positive signed PCM8 samples in main RAM.
  bus.write32(NDSBus::Cpu::Arm7, 0x02000000u, 0x40404040u);
  bus.write32(NDSBus::Cpu::Arm7, 0x04000400u, 0x02000000u); // SAD
  bus.write32(NDSBus::Cpu::Arm7, 0x04000404u, 0x0000FFFFu); // timer, loop point
  bus.write32(NDSBus::Cpu::Arm7, 0x04000408u, 1u);           // one word
  bus.write32(NDSBus::Cpu::Arm7, 0x0400040Cu,
              (1u << 31u) | (1u << 27u) | (127u << 16u) | 127u);           // start, hard left
  bus.write16(NDSBus::Cpu::Arm7, 0x04000500u, 0x807Fu);      // master on
  apu.process(bus, 700u, 48000, audio);

  assert(audio.size() == 2u);
  assert(audio[0] > 0.0f);
  assert(audio[1] == 0.0f);
  assert(apu.channels()[0].active);
  assert(apu.channels()[0].format == 0u);
  assert((bus.read32(NDSBus::Cpu::Arm7, 0x0400040Cu) &
          (1u << 31u)) == 0u);  // start bit self-clears

  // PCM16 on channel 1, hard right. The sample is positive and looped.
  audio.clear();
  bus.write32(NDSBus::Cpu::Arm7, 0x0400040Cu, 0u); // mute channel 0
  bus.write32(NDSBus::Cpu::Arm7, 0x02000004u, 0x20002000u);
  bus.write32(NDSBus::Cpu::Arm7, 0x04000410u, 0x02000004u);
  bus.write32(NDSBus::Cpu::Arm7, 0x04000414u, 0x0000FF00u);
  bus.write32(NDSBus::Cpu::Arm7, 0x04000418u, 4u);
  bus.write32(NDSBus::Cpu::Arm7, 0x0400041Cu,
              (1u << 31u) | (1u << 27u) | (127u << 16u) | (1u << 29u) | 127u);
  apu.process(bus, 700u, 48000, audio);
  assert(audio.size() == 2u);
  assert(audio[0] > 0.0f);
  assert(audio[1] > audio[0]);

  // Master disable silences the output without stopping channel state.
  audio.clear();
  bus.write16(NDSBus::Cpu::Arm7, 0x04000500u, 0u);
  apu.process(bus, 700u, 48000, audio);
  assert(audio.size() == 2u);
  assert(audio[0] == 0.0f && audio[1] == 0.0f);

  apu.reset();
  assert(!apu.channels()[0].active);
  assert(!apu.channels()[1].active);
}

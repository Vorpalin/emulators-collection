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
  bus.write32(NDSBus::Cpu::Arm7, 0x04000404u, 0x0000FE0Cu); // timer, loop point
  bus.write32(NDSBus::Cpu::Arm7, 0x04000408u, 1u);           // one word
  bus.write32(NDSBus::Cpu::Arm7, 0x0400040Cu,
              (1u << 31u) | (1u << 27u) | 127u);           // start, hard left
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
  assert(audio[0] == 0.0f);
  assert(audio[1] > 0.0f);

  // Master disable silences the output without stopping channel state.
  audio.clear();
  bus.write16(NDSBus::Cpu::Arm7, 0x04000500u, 0u);
  apu.process(bus, 700u, 48000, audio);
  assert(audio.size() == 2u);
  assert(audio[0] == 0.0f && audio[1] == 0.0f);


  // IMA ADPCM: predictor/index header followed by low-nibble-first data.
  // A 0x7 nibble raises a zero predictor; the following 0xF lowers it.
  apu.reset();
  audio.clear();
  bus.write32(NDSBus::Cpu::Arm7, 0x02000020u, 0x00000000u);
  bus.write32(NDSBus::Cpu::Arm7, 0x02000024u, 0x000000F7u);
  bus.write32(NDSBus::Cpu::Arm7, 0x04000420u, 0x02000020u);
  bus.write32(NDSBus::Cpu::Arm7, 0x04000424u, 0x0000FE0Cu);
  bus.write32(NDSBus::Cpu::Arm7, 0x04000428u, 2u);
  bus.write32(NDSBus::Cpu::Arm7, 0x0400042Cu,
              (1u << 31u) | (1u << 27u) | (2u << 29u) | 127u);
  bus.write16(NDSBus::Cpu::Arm7, 0x04000500u, 0x807Fu);
  apu.process(bus, 700u, 48000, audio);
  assert(apu.channels()[2].active);
  assert(apu.channels()[2].format == 2u);
  assert(apu.channels()[2].currentSample > 0);
  audio.clear();
  apu.process(bus, 700u, 48000, audio);
  assert(apu.channels()[2].currentSample < 0);

  // The final decoded ADPCM sample remains observable for one complete
  // timer interval before the channel stops and clears its state.
  for (unsigned sample = 0;
       sample < 16u && !apu.channels()[2].stopPending; ++sample) {
    audio.clear();
    apu.process(bus, 700u, 48000, audio);
  }
  assert(apu.channels()[2].stopPending);
  assert(apu.channels()[2].active);
  audio.clear();
  apu.process(bus, 700u, 48000, audio);
  assert(!apu.channels()[2].active);
  assert(!apu.channels()[2].stopPending);

  // Processing an identical cycle interval in one or several scheduler
  // slices must produce identical host frames and channel state.
  NDSBus wholeBus;
  NDSBus splitBus;
  const auto configurePcm = [](NDSBus& target) {
    target.write32(NDSBus::Cpu::Arm7, 0x02000000u, 0x40302010u);
    target.write32(NDSBus::Cpu::Arm7, 0x04000400u, 0x02000000u);
    target.write32(NDSBus::Cpu::Arm7, 0x04000404u, 0x0000FE0Cu);
    target.write32(NDSBus::Cpu::Arm7, 0x04000408u, 1u);
    target.write32(NDSBus::Cpu::Arm7, 0x0400040Cu,
                   (1u << 31u) | 127u | (64u << 16u));
    target.write16(NDSBus::Cpu::Arm7, 0x04000500u, 0x807Fu);
  };
  configurePcm(wholeBus);
  configurePcm(splitBus);
  NDSAPU wholeApu;
  NDSAPU splitApu;
  std::vector<float> wholeAudio;
  std::vector<float> splitAudio;
  wholeApu.process(wholeBus, 2130u, 48000, wholeAudio);
  for (unsigned slice = 0; slice < 3; ++slice)
    splitApu.process(splitBus, 710u, 48000, splitAudio);
  assert(wholeAudio == splitAudio);
  assert(wholeApu.channels()[0].position == splitApu.channels()[0].position);
  assert(wholeApu.channels()[0].timerCounter ==
         splitApu.channels()[0].timerCounter);

  // PSG square-wave generation on channel 8 is timer-driven and does not
  // fetch sample data from SAD. Duty 0 is low after its first phase step.
  apu.reset();
  audio.clear();
  bus.write32(NDSBus::Cpu::Arm7, 0x04000484u, 0x0000FD46u); // period 698
  bus.write32(NDSBus::Cpu::Arm7, 0x04000488u, 0u);
  bus.write32(NDSBus::Cpu::Arm7, 0x0400048Cu,
              (1u << 31u) | (3u << 29u) | (64u << 16u) | 127u);
  bus.write16(NDSBus::Cpu::Arm7, 0x04000500u, 0x807Fu);
  apu.process(bus, 700u, 48000, audio);
  assert(apu.channels()[8].active);
  assert(apu.channels()[8].format == 3u);
  assert(apu.channels()[8].psgPhase == 1u);
  assert(apu.channels()[8].currentSample < 0);

  // Noise channel 14 advances its 15-bit LFSR rather than reading sample RAM.
  bus.write32(NDSBus::Cpu::Arm7, 0x040004E4u, 0x0000FD46u);
  bus.write32(NDSBus::Cpu::Arm7, 0x040004E8u, 0u);
  bus.write32(NDSBus::Cpu::Arm7, 0x040004ECu,
              (1u << 31u) | (3u << 29u) | (64u << 16u) | 127u);
  const uint16_t initialNoise = apu.channels()[14].noiseLfsr;
  apu.process(bus, 1400u, 48000, audio);
  assert(apu.channels()[14].active);
  assert(apu.channels()[14].noiseLfsr != initialNoise);

  apu.reset();
  assert(!apu.channels()[0].active);
  assert(!apu.channels()[1].active);
}

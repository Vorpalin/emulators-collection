#include "emulators/bus/gba_bus/GBABios.hh"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <vector>

#include "emulators/bus/gba_bus/GBABus.hh"
#include "emulators/cpu/ARM7TDMI/ARM7TDMI.hh"

namespace {
// Flags the game's interrupt handler sets for IntrWait (mirror of 0x3007FF8).
constexpr uint32_t kBiosFlags = 0x03007FF8u;
// Largest valid decompression target (the whole of EWRAM).
constexpr std::size_t kMaxOutput = 0x40000;

int32_t signed16(uint32_t value) {
  return static_cast<int16_t>(static_cast<uint16_t>(value));
}

uint32_t midiKeyToFrequency(uint32_t waveFrequency, int key,
                            uint8_t fineAdjust) {
  static constexpr uint64_t kFrequencyTable[12] = {
      2147483648ull, 2275179671ull, 2410468894ull, 2553802834ull,
      2705659852ull, 2866546760ull, 3037000500ull, 3217589947ull,
      3408917802ull, 3611622603ull, 3826380858ull, 4053909305ull};
  key = std::clamp(key, 0, 255);
  const auto scale = [](unsigned midiKey) -> uint64_t {
    const int octaveShift = 14 - static_cast<int>(midiKey / 12u);
    const uint64_t semitone = kFrequencyTable[midiKey % 12u];
    return octaveShift >= 0
               ? semitone >> static_cast<unsigned>(octaveShift)
               : semitone << static_cast<unsigned>(-octaveShift);
  };
  const uint64_t first = scale(static_cast<unsigned>(key));
  const uint64_t next = scale(static_cast<unsigned>(key + 1));
  const int64_t delta = static_cast<int64_t>(next) -
                        static_cast<int64_t>(first);
  const uint64_t interpolated = static_cast<uint64_t>(
      static_cast<int64_t>(first) +
      (delta * static_cast<int64_t>(fineAdjust)) / 256);
  // Keep the Q32.32 scale intact above key 179, where the multiplier is
  // greater than one. Splitting integer and fractional parts avoids both
  // truncating the octave and overflowing a 64-bit intermediate.
  const uint64_t integer = interpolated >> 32u;
  const uint64_t fraction = interpolated & 0xFFFFFFFFull;
  const uint64_t result =
      uint64_t{waveFrequency} * integer +
      ((uint64_t{waveFrequency} * fraction) >> 32u);
  return static_cast<uint32_t>(
      std::min<uint64_t>(result, 0xFFFFFFFFull));
}

// angle is 0..0xFFFF for a full turn.
void rotationMatrix(int32_t sx, int32_t sy, uint32_t angle, int32_t (&m)[4]) {
  const double theta =
      static_cast<double>((angle >> 8u) & 0xFFu) * std::numbers::pi / 128.0;
  const double cosine = std::cos(theta), sine = std::sin(theta);
  m[0] = static_cast<int32_t>(sx * cosine);
  m[1] = static_cast<int32_t>(-sx * sine);
  m[2] = static_cast<int32_t>(sy * sine);
  m[3] = static_cast<int32_t>(sy * cosine);
}
}  // namespace

void GBABios::installStub(std::array<uint8_t, kSize>& rom) {
  rom.fill(0);
  // IRQ vector: call the handler stored at 0x03007FFC, then return.
  constexpr uint32_t code[] = {
      0xE92D500Fu,  // stmfd sp!, {r0-r3, r12, lr}
      0xE3A00301u,  // mov   r0, #0x04000000
      0xE28FE000u,  // add   lr, pc, #0
      0xE510F004u,  // ldr   pc, [r0, #-4]
      0xE8BD500Fu,  // ldmfd sp!, {r0-r3, r12, lr}
      0xE25EF004u,  // subs  pc, lr, #4
  };
  std::size_t address = 0x18;
  for (const uint32_t word : code)
    for (unsigned shift = 0; shift < 32; shift += 8)
      rom[address++] = static_cast<uint8_t>(word >> shift);
}

void GBABios::directBoot(ARM7TDMI& cpu) {
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor));
  cpu.setReg(ARM7TDMI::kSp, 0x03007FE0u);
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kIrq));
  cpu.setReg(ARM7TDMI::kSp, 0x03007FA0u);
  cpu.setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
  cpu.setReg(ARM7TDMI::kSp, 0x03007F00u);
  cpu.setReg(ARM7TDMI::kPc, 0x08000000u);
}

bool GBABios::softwareInterrupt(uint32_t number) {
  ARM7TDMI& cpu = bus_.cpu();
  const uint32_t r0 = cpu.reg(0), r1 = cpu.reg(1), r2 = cpu.reg(2);
  switch (number) {
    case 0x01: {  // RegisterRamReset
      if (r0 & 0x01u)
        for (uint32_t a = 0x02000000u; a < 0x02040000u; a += 4)
          bus_.write32(a, 0);
      if (r0 & 0x02u)  // The top 0x200 bytes of IWRAM hold the stacks.
        for (uint32_t a = 0x03000000u; a < 0x03007E00u; a += 4)
          bus_.write32(a, 0);
      if (r0 & 0x04u)
        for (uint32_t a = 0x05000000u; a < 0x05000400u; a += 4)
          bus_.write32(a, 0);
      if (r0 & 0x08u)
        for (uint32_t a = 0x06000000u; a < 0x06018000u; a += 4)
          bus_.write32(a, 0);
      if (r0 & 0x10u)
        for (uint32_t a = 0x07000000u; a < 0x07000400u; a += 4)
          bus_.write32(a, 0);
      return true;
    }
    case 0x02:  // Halt
    case 0x03:  // Stop
      bus_.halt();
      return true;
    case 0x04:  // IntrWait
      waitForInterrupt(r0 != 0, static_cast<uint16_t>(r1));
      return true;
    case 0x05:  // VBlankIntrWait
      cpu.setReg(1, 1);
      waitForInterrupt(r0 != 0 || r1 != 1, 1);
      return true;
    case 0x06:  // Div
      divide(static_cast<int32_t>(r0), static_cast<int32_t>(r1));
      return true;
    case 0x07:  // DivArm
      divide(static_cast<int32_t>(r1), static_cast<int32_t>(r0));
      return true;
    case 0x08:  // Sqrt
      cpu.setReg(0, static_cast<uint32_t>(std::sqrt(static_cast<double>(r0))));
      return true;
    case 0x09:    // ArcTan
    case 0x0A: {  // ArcTan2
      const double x = number == 0x09 ? 16384.0 : signed16(r0);
      const double y = signed16(number == 0x09 ? r0 : r1);
      const double turns = std::atan2(y, x) / (2.0 * std::numbers::pi);
      cpu.setReg(0, static_cast<uint32_t>(
                        static_cast<int32_t>(std::lround(turns * 65536.0))) &
                        0xFFFFu);
      return true;
    }
    case 0x0B:  // CpuSet
      cpuSet(false);
      return true;
    case 0x0C:  // CpuFastSet
      cpuSet(true);
      return true;
    case 0x0D:  // GetBiosChecksum
      cpu.setReg(0, 0xBAAE187Fu);
      return true;
    case 0x0E:
      bgAffineSet();
      return true;
    case 0x0F:
      objAffineSet();
      return true;
    case 0x10:
      bitUnpack();
      return true;
    case 0x11:  // LZ77 to work RAM
      lz77(1);
      return true;
    case 0x12:  // LZ77 to video RAM
      lz77(2);
      return true;
    case 0x13:  // HuffmanUnComp
      huffman();
      return true;
    case 0x14:
      runLength(1);
      return true;
    case 0x15:
      runLength(2);
      return true;
    case 0x16:
      differenceFilter(1);
      return true;
    case 0x17:
      differenceFilter(2);
      return true;
    case 0x18:
      differenceFilter(4);
      return true;
    case 0x19: {  // SoundBiasChange
      const uint16_t bias = r0 == 0 ? 0u : 0x0200u;
      // SoundBiasChange selects the complete hardware bias value. In
      // particular, a zero argument must clear the register rather than
      // preserving stale resolution bits from an earlier sound mode.
      bus_.write16(0x04000088u, bias);
      return true;
    }
    case 0x1A:  // SoundDriverInit
      soundDriverInit(r0);
      return true;
    case 0x1B:  // SoundDriverMode
      soundDriverMode(r0);
      return true;
    case 0x1C:  // SoundDriverMain
      soundDriverMain();
      return true;
    case 0x1D:  // SoundDriverVSync
      soundDriverVSync(true);
      return true;
    case 0x1E:  // SoundChannelClear
      soundChannelClear();
      return true;
    case 0x28:  // SoundDriverVSyncOff
      soundDriverVSync(false);
      return true;
    case 0x29:  // SoundDriverVSyncOn
      soundDriverVSync(true);
      return true;
    case 0x20: {  // MusicPlayerOpen / MPlayOpen
      const uint32_t player = r0;
      const uint32_t tracks = r1;
      const uint32_t count = std::clamp<uint32_t>(r2, 1u, 16u);
      const auto validRam = [](uint32_t address, uint32_t size) {
        const uint64_t end = uint64_t{address} + size;
        return (address >= 0x02000000u && end <= 0x02040000u) ||
               (address >= 0x03000000u && end <= 0x03008000u);
      };
      if (!validRam(player, 0x40u) || !validRam(tracks, count * 0x50u))
        return true;
      const uint32_t soundArea = bus_.read32(0x03007FF0u);
      const bool validSoundArea = validRam(soundArea, 0x0FB0u) &&
                                  bus_.read32(soundArea) == 0x68736D53u;
      bus_.write32(player + 0x00u, 0u);
      bus_.write32(player + 0x04u, 0x80000000u);
      bus_.write32(player + 0x18u, validSoundArea ? soundArea + 0x40u : 0u);
      bus_.write8(player + 0x08u, static_cast<uint8_t>(count));
      bus_.write8(player + 0x09u, 0u);
      bus_.write16(player + 0x1Cu, 0x0096u);
      bus_.write16(player + 0x1Eu, 0x0100u);
      bus_.write16(player + 0x20u, 0x0096u);
      bus_.write16(player + 0x22u, 0u);
      bus_.write16(player + 0x24u, 0u);
      bus_.write16(player + 0x26u, 0u);
      bus_.write16(player + 0x28u, 0x0100u);
      bus_.write32(player + 0x2Cu, tracks);
      bus_.write32(player + 0x30u, 0u);
      bus_.write32(player + 0x34u, 0x68736D53u);
      bus_.write32(player + 0x38u, 0u);
      bus_.write32(player + 0x3Cu, 0u);
      registerMusicPlayer(player);
      for (uint32_t i = 0; i < count; ++i) {
        const uint32_t track = tracks + i * 0x50u;
        bus_.write8(track, 0u);
        bus_.write32(track + 0x40u, 0u);
      }
      return true;
    }
    case 0x21: {  // MusicPlayerStart / MPlayStart
      const uint32_t player = r0;
      const uint32_t song = r1;
      const auto validRam = [](uint32_t address, uint32_t size) {
        const uint64_t end = uint64_t{address} + size;
        return (address >= 0x02000000u && end <= 0x02040000u) ||
               (address >= 0x03000000u && end <= 0x03008000u);
      };
      const auto validReadable = [&validRam](uint32_t address, uint32_t size) {
        const uint64_t end = uint64_t{address} + size;
        return validRam(address, size) ||
               (address >= 0x08000000u && end <= 0x0E000000u);
      };
      if (!validRam(player, 0x40u) || !validReadable(song, 8u) ||
          bus_.read32(player + 0x34u) != 0x68736D53u)
        return true;
      const unsigned opened = std::min<unsigned>(bus_.read8(player + 0x08u), 16u);
      const uint32_t trackArray = bus_.read32(player + 0x2Cu);
      if (!validRam(trackArray, opened * 0x50u)) return true;
      const unsigned songTracks = std::min<unsigned>(bus_.read8(song), opened);
      if (!validReadable(song, 8u + songTracks * 4u)) return true;
      const uint8_t songPriority = bus_.read8(song + 2u);
      const bool currentlyPlaying =
          (bus_.read32(player + 0x04u) & 0x80000000u) == 0u &&
          (bus_.read8(trackArray) & 0x80u) != 0u;
      if (bus_.read8(player + 0x0Bu) != 0u && currentlyPlaying &&
          bus_.read8(player + 0x09u) > songPriority)
        return true;
      // Restarting a player releases its previous PCM voices before the
      // track workspace is reinitialized by MPlayMain.
      for (unsigned i = 0; i < opened; ++i) {
        const uint32_t track = trackArray + i * 0x50u;
        uint32_t channel = bus_.read32(track + 0x20u);
        while (validRam(channel, 0x40u)) {
          const uint32_t next = bus_.read32(channel + 0x34u);
          bus_.write8(channel, 0u);
          bus_.write32(channel + 0x2Cu, 0u);
          bus_.write32(channel + 0x30u, 0u);
          bus_.write32(channel + 0x34u, 0u);
          channel = next;
        }
        bus_.write32(track + 0x20u, 0u);
      }
      bus_.write32(player + 0x04u, 0u);
      bus_.write32(player + 0x00u, song);
      bus_.write8(player + 0x09u, bus_.read8(song + 2u));
      bus_.write32(player + 0x30u, bus_.read32(song + 4u));
      bus_.write16(player + 0x1Cu, 0x0096u);
      bus_.write16(player + 0x1Eu, 0x0100u);
      bus_.write16(player + 0x20u, 0x0096u);
      bus_.write16(player + 0x22u, 0u);
      bus_.write16(player + 0x24u, 0u);
      bus_.write16(player + 0x26u, 0u);
      bus_.write16(player + 0x28u, 0x0100u);
      for (unsigned i = 0; i < opened; ++i) {
        const uint32_t track = trackArray + i * 0x50u;
        if (i < songTracks) {
          bus_.write8(track, 0xC0u);
          bus_.write32(track + 0x40u, bus_.read32(song + 8u + i * 4u));
        } else {
          bus_.write8(track, 0u);
          bus_.write32(track + 0x40u, 0u);
        }
      }
      const uint8_t songReverb = bus_.read8(song + 3u);
      if (songReverb & 0x80u) soundDriverMode(songReverb);
      return true;
    }
    case 0x22: {  // MusicPlayerStop / MPlayStop
      const uint32_t player = r0;
      const auto validRam = [](uint32_t address, uint32_t size) {
        const uint64_t end = uint64_t{address} + size;
        return (address >= 0x02000000u && end <= 0x02040000u) ||
               (address >= 0x03000000u && end <= 0x03008000u);
      };
      if (!validRam(player, 0x40u) ||
          bus_.read32(player + 0x34u) != 0x68736D53u)
        return true;
      const uint32_t trackArray = bus_.read32(player + 0x2Cu);
      const unsigned count =
          std::min<unsigned>(bus_.read8(player + 0x08u), 16u);
      if (!validRam(trackArray, count * 0x50u)) return true;
      // TrackStop kills each channel immediately but preserves the
      // track flags and command pointers for MPlayContinue.
      for (unsigned i = 0; i < count; ++i) {
        const uint32_t track = trackArray + i * 0x50u;
        uint32_t channel = bus_.read32(track + 0x20u);
        while (validRam(channel, 0x40u)) {
          const uint32_t next = bus_.read32(channel + 0x34u);
          bus_.write8(channel, 0u);
          bus_.write32(channel + 0x2Cu, 0u);
          bus_.write32(channel + 0x30u, 0u);
          bus_.write32(channel + 0x34u, 0u);
          channel = next;
        }
        bus_.write32(track + 0x20u, 0u);
      }
      bus_.write32(player + 0x04u, bus_.read32(player + 0x04u) | 0x80000000u);
      return true;
    }
    case 0x23: {  // MusicPlayerContinue / MPlayContinue
      const uint32_t player = r0;
      const auto validRam = [](uint32_t address, uint32_t size) {
        const uint64_t end = uint64_t{address} + size;
        return (address >= 0x02000000u && end <= 0x02040000u) ||
               (address >= 0x03000000u && end <= 0x03008000u);
      };
      if (validRam(player, 0x40u) &&
          bus_.read32(player + 0x34u) == 0x68736D53u)
        bus_.write32(player + 0x04u, bus_.read32(player + 0x04u) & ~0x80000000u);
      return true;
    }
    case 0x24: {  // MusicPlayerFadeOut / MPlayFadeOut
      const uint32_t player = r0;
      const auto validRam = [](uint32_t address, uint32_t size) {
        const uint64_t end = uint64_t{address} + size;
        return (address >= 0x02000000u && end <= 0x02040000u) ||
               (address >= 0x03000000u && end <= 0x03008000u);
      };
      if (validRam(player, 0x40u) &&
          bus_.read32(player + 0x34u) == 0x68736D53u) {
        const uint16_t speed = static_cast<uint16_t>(r1);
        bus_.write16(player + 0x24u, speed);
        bus_.write16(player + 0x26u, speed);
        bus_.write16(player + 0x28u, 0x0100u);
      }
      return true;
    }
    case 0x1F: {  // MidiKey2Freq
      const uint32_t baseFrequency = bus_.read32(r0 + 4u);
      cpu.setReg(0, midiKeyToFrequency(baseFrequency, static_cast<int>(r1),
                                       static_cast<uint8_t>(r2)));
      return true;
    }
    default:
      return false;
  }
}

// The PC already points past the SWI. While the flag is missing it is moved
// back, so the call is evaluated again after each interrupt handler returns.
void GBABios::waitForInterrupt(bool discardOld, uint16_t mask) {
  ARM7TDMI& cpu = bus_.cpu();
  const uint16_t flags = bus_.read16(kBiosFlags);
  bus_.write16(0x04000208u, 1);
  if (!discardOld && (flags & mask) != 0) {
    bus_.write16(kBiosFlags, static_cast<uint16_t>(flags & ~mask));
    return;
  }
  if (discardOld)
    bus_.write16(kBiosFlags, static_cast<uint16_t>(flags & ~mask));
  cpu.setReg(0, 0);
  cpu.setReg(ARM7TDMI::kPc,
             cpu.reg(ARM7TDMI::kPc) - (cpu.thumbState() ? 2u : 4u));
  bus_.halt();
}

void GBABios::divide(int32_t numerator, int32_t denominator) {
  ARM7TDMI& cpu = bus_.cpu();
  // 64-bit maths: INT32_MIN / -1 must not overflow. Division by zero hangs on
  // hardware; return a harmless result instead.
  const int64_t n = numerator, d = denominator;
  const int64_t quotient = d == 0 ? (n < 0 ? -1 : 1) : n / d;
  const int64_t remainder = d == 0 ? n : n % d;
  cpu.setReg(0, static_cast<uint32_t>(quotient));
  cpu.setReg(1, static_cast<uint32_t>(remainder));
  cpu.setReg(3, static_cast<uint32_t>(quotient < 0 ? -quotient : quotient));
}

void GBABios::cpuSet(bool fast) {
  ARM7TDMI& cpu = bus_.cpu();
  uint32_t source = cpu.reg(0), destination = cpu.reg(1);
  const uint32_t control = cpu.reg(2);
  const bool fill = (control & (1u << 24u)) != 0;
  const bool words = fast || (control & (1u << 26u)) != 0;
  uint32_t count = control & 0x1FFFFFu;
  if (fast) count = (count + 7u) & ~7u;
  const uint32_t step = words ? 4u : 2u;
  source &= ~(step - 1u);
  destination &= ~(step - 1u);
  for (uint32_t i = 0; i < count; ++i) {
    if (words)
      bus_.write32(destination, bus_.read32(source));
    else
      bus_.write16(destination, bus_.read16(source));
    destination += step;
    if (!fill) source += step;
  }
}

void GBABios::bgAffineSet() {
  ARM7TDMI& cpu = bus_.cpu();
  uint32_t source = cpu.reg(0), destination = cpu.reg(1);
  const uint32_t count = std::min<uint32_t>(cpu.reg(2), 256u);
  for (uint32_t i = 0; i < count; ++i, source += 20, destination += 16) {
    const auto originX = static_cast<int32_t>(bus_.read32(source));
    const auto originY = static_cast<int32_t>(bus_.read32(source + 4));
    const int32_t screenX = signed16(bus_.read16(source + 8));
    const int32_t screenY = signed16(bus_.read16(source + 10));
    int32_t m[4];
    rotationMatrix(signed16(bus_.read16(source + 12)),
                   signed16(bus_.read16(source + 14)), bus_.read16(source + 16),
                   m);
    for (unsigned n = 0; n < 4; ++n)
      bus_.write16(destination + n * 2, static_cast<uint16_t>(m[n]));
    bus_.write32(
        destination + 8,
        static_cast<uint32_t>(originX - m[0] * screenX - m[1] * screenY));
    bus_.write32(
        destination + 12,
        static_cast<uint32_t>(originY - m[2] * screenX - m[3] * screenY));
  }
}

void GBABios::objAffineSet() {
  ARM7TDMI& cpu = bus_.cpu();
  uint32_t source = cpu.reg(0), destination = cpu.reg(1);
  const uint32_t count = std::min<uint32_t>(cpu.reg(2), 128u);
  const uint32_t stride = cpu.reg(3);
  for (uint32_t i = 0; i < count; ++i, source += 8) {
    int32_t m[4];
    rotationMatrix(signed16(bus_.read16(source)),
                   signed16(bus_.read16(source + 2)), bus_.read16(source + 4),
                   m);
    for (unsigned n = 0; n < 4; ++n, destination += stride)
      bus_.write16(destination, static_cast<uint16_t>(m[n]));
  }
}

void GBABios::bitUnpack() {
  ARM7TDMI& cpu = bus_.cpu();
  uint32_t source = cpu.reg(0), destination = cpu.reg(1);
  const uint32_t info = cpu.reg(2);
  const uint32_t length = bus_.read16(info);
  const unsigned sourceWidth = bus_.read8(info + 2);
  const unsigned destinationWidth = bus_.read8(info + 3);
  const uint32_t offset = bus_.read32(info + 4);
  if (sourceWidth == 0 || sourceWidth > 8 || destinationWidth == 0 ||
      destinationWidth > 32)
    return;
  uint32_t word = 0;
  unsigned filled = 0;
  for (uint32_t i = 0; i < length; ++i) {
    const unsigned byte = bus_.read8(source++);
    for (unsigned bit = 0; bit < 8; bit += sourceWidth) {
      uint32_t value = (byte >> bit) & ((1u << sourceWidth) - 1u);
      if (value != 0 || (offset & 0x80000000u) != 0)
        value += offset & 0x7FFFFFFFu;
      word |= value << filled;
      filled += destinationWidth;
      if (filled >= 32) {
        bus_.write32(destination, word);
        destination += 4;
        word = 0;
        filled = 0;
      }
    }
  }
}

// Video RAM ignores byte writes, so those variants emit halfwords.
void GBABios::writeBlock(uint32_t destination, const uint8_t* data,
                         std::size_t size, unsigned width) {
  for (std::size_t i = 0; i < size; i += width) {
    if (width == 1) {
      bus_.write8(destination + static_cast<uint32_t>(i), data[i]);
    } else {
      const unsigned high = i + 1 < size ? data[i + 1] : 0;
      bus_.write16(destination + static_cast<uint32_t>(i),
                   static_cast<uint16_t>(data[i] | (high << 8u)));
    }
  }
}

void GBABios::lz77(unsigned width) {
  ARM7TDMI& cpu = bus_.cpu();
  uint32_t source = cpu.reg(0);
  const std::size_t size =
      std::min<std::size_t>(bus_.read32(source) >> 8u, kMaxOutput);
  source += 4;
  std::vector<uint8_t> out;
  out.reserve(size);
  while (out.size() < size) {
    const uint8_t flags = bus_.read8(source++);
    for (unsigned mask = 0x80; mask != 0 && out.size() < size; mask >>= 1u) {
      if ((flags & mask) == 0) {
        out.push_back(bus_.read8(source++));
        continue;
      }
      const unsigned first = bus_.read8(source++);
      const unsigned second = bus_.read8(source++);
      const std::size_t distance = (((first & 0x0Fu) << 8u) | second) + 1u;
      for (unsigned n = (first >> 4u) + 3u; n != 0 && out.size() < size; --n)
        out.push_back(distance <= out.size() ? out[out.size() - distance] : 0);
    }
  }
  writeBlock(cpu.reg(1), out.data(), out.size(), width);
}

void GBABios::runLength(unsigned width) {
  ARM7TDMI& cpu = bus_.cpu();
  uint32_t source = cpu.reg(0);
  const std::size_t size =
      std::min<std::size_t>(bus_.read32(source) >> 8u, kMaxOutput);
  source += 4;
  std::vector<uint8_t> out;
  out.reserve(size + 130);
  while (out.size() < size) {
    const uint8_t flag = bus_.read8(source++);
    if (flag & 0x80u) {
      out.insert(out.end(), (flag & 0x7Fu) + 3u, bus_.read8(source++));
    } else {
      for (unsigned n = (flag & 0x7Fu) + 1u; n != 0; --n)
        out.push_back(bus_.read8(source++));
    }
  }
  writeBlock(cpu.reg(1), out.data(), size, width);
}




void GBABios::registerMusicPlayer(uint32_t player) {
  for (auto& entry : musicPlayers_)
    if (entry == player) return;
  for (auto& entry : musicPlayers_) {
    if (entry == 0u) { entry = player; return; }
  }
}

void GBABios::musicPlayerMain() {
  static constexpr uint8_t clocks[48] = {
      1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,
      17,18,19,20,21,22,23,24,28,30,32,36,40,42,44,48,
      52,54,56,60,64,66,68,72,76,78,80,84,88,90,92,96};
  const auto validRam = [](uint32_t a, uint32_t n) {
    const uint64_t e = uint64_t{a} + n;
    return (a >= 0x02000000u && e <= 0x02040000u) ||
           (a >= 0x03000000u && e <= 0x03008000u);
  };
  const auto validReadable = [&validRam](uint32_t address, uint32_t size) {
    const uint64_t end = uint64_t{address} + size;
    return validRam(address, size) ||
           (address >= 0x08000000u && end <= 0x0E000000u);
  };
  const uint32_t area = bus_.read32(0x03007FF0u);
  if (!validRam(area, 0x0FB0u)) return;

  for (uint32_t player : musicPlayers_) {
    if (!player || !validRam(player, 0x40u) ||
        bus_.read32(player + 0x34u) != 0x68736D53u ||
        (bus_.read32(player + 4u) & 0x80000000u)) continue;
    const unsigned count = std::min<unsigned>(bus_.read8(player + 8u), 16u);
    const uint32_t tracks = bus_.read32(player + 0x2Cu);
    const uint32_t toneTable = bus_.read32(player + 0x30u);
    if (!validRam(tracks, count * 0x50u)) continue;
    const uint32_t tempoU = std::max<uint32_t>(1u, bus_.read16(player + 0x1Eu));
    uint32_t tempoD = bus_.read16(player + 0x1Cu);
    if (!tempoD) tempoD = 300u;
    const uint32_t tempoI = std::max<uint32_t>(1u, (tempoD * tempoU) >> 8u);
    bus_.write16(player + 0x20u, static_cast<uint16_t>(tempoI));
    uint32_t tempoC = bus_.read16(player + 0x22u) + tempoI;
    const unsigned ticks = tempoC / 150u;
    tempoC %= 150u;
    bus_.write16(player + 0x22u, static_cast<uint16_t>(tempoC));
    if (ticks != 0u)
      bus_.write32(player + 0x0Cu, bus_.read32(player + 0x0Cu) + ticks);

    for (unsigned n = 0; n < count; ++n) {
      const uint32_t t = tracks + n * 0x50u;
      uint8_t flags = bus_.read8(t);
      if (!(flags & 0x80u)) continue;
      if (flags & 0x40u) {
        for (uint32_t offset = 0; offset < 0x40u; offset += 4u)
          bus_.write32(t + offset, 0u);
        flags = 0x80u;
        bus_.write8(t + 0x0Fu, 2u);  // bend range
        bus_.write8(t + 0x13u, 64u); // track volume multiplier
        bus_.write8(t + 0x19u, 22u);
        bus_.write8(t + 0x24u, 1u);
        bus_.write8(t, flags);
      }
      if (ticks == 0u) continue;
      for (unsigned tickIndex = 0; tickIndex < ticks; ++tickIndex) {
        flags = bus_.read8(t);
        if ((flags & 0x80u) == 0u) break;
        uint32_t pc = bus_.read32(t + 0x40u);

      // Apply pending TrkVolPitSet updates to an already sounding channel.
      if ((flags & 0x0Fu) != 0u) {
        const uint32_t channel = bus_.read32(t + 0x20u);
        const uint8_t modType = bus_.read8(t + 0x18u);
        const int modM = static_cast<int8_t>(bus_.read8(t + 0x16u));
        if (flags & 0x03u) {
          int volume = static_cast<int>(
              (static_cast<unsigned>(bus_.read8(t + 0x12u)) *
               bus_.read8(t + 0x13u)) >> 5u);
          volume = (volume * bus_.read16(player + 0x28u)) >> 8u;
          if (modType == 1u) volume = (volume * (modM + 128)) >> 7;
          int pan = 2 * static_cast<int8_t>(bus_.read8(t + 0x14u)) +
                    static_cast<int8_t>(bus_.read8(t + 0x15u));
          if (modType == 2u) pan += modM;
          pan = std::clamp(pan, -128, 127);
          const unsigned rightBase = static_cast<unsigned>(std::clamp(
              ((pan + 128) * volume) >> 8, 0, 255));
          const unsigned leftBase = static_cast<unsigned>(std::clamp(
              ((127 - pan) * volume) >> 8, 0, 255));
          bus_.write8(t + 0x10u, static_cast<uint8_t>(rightBase));
          bus_.write8(t + 0x11u, static_cast<uint8_t>(leftBase));
          uint32_t voice = channel;
          while (validRam(voice, 0x40u)) {
            const uint32_t next = bus_.read32(voice + 0x34u);
            const unsigned velocity = bus_.read8(voice + 0x12u);
            bus_.write8(voice + 2u, static_cast<uint8_t>(
                (rightBase * velocity) / 127u));
            bus_.write8(voice + 3u, static_cast<uint8_t>(
                (leftBase * velocity) / 127u));
            voice = next;
          }
        }
        if (flags & 0x0Cu) {
          const int bend = static_cast<int8_t>(bus_.read8(t + 0x0Eu)) *
                           static_cast<int>(bus_.read8(t + 0x0Fu));
          const int pitch =
              (static_cast<int8_t>(bus_.read8(t + 0x0Cu)) + bend) * 4 +
              static_cast<int8_t>(bus_.read8(t + 0x0Au)) * 256 +
              static_cast<int8_t>(bus_.read8(t + 0x0Bu)) * 256 +
              static_cast<int8_t>(bus_.read8(t + 0x0Du)) +
              (modType == 0u ? modM * 16 : 0);
          const int keyM = pitch >= 0 ? pitch / 256 : -((-pitch + 255) / 256);
          const uint8_t pitM = static_cast<uint8_t>(pitch);
          bus_.write8(t + 8u, static_cast<uint8_t>(keyM));
          bus_.write8(t + 9u, pitM);
          uint32_t voice = channel;
          while (validRam(voice, 0x40u)) {
            const uint32_t next = bus_.read32(voice + 0x34u);
            const uint32_t wave = bus_.read32(voice + 0x24u);
            if (validReadable(wave, 16u)) {
              const int adjustedKey = std::max(
                  0, static_cast<int>(bus_.read8(voice + 8u)) + keyM);
              bus_.write32(voice + 0x20u,
                           midiKeyToFrequency(bus_.read32(wave + 4u),
                                              adjustedKey, pitM));
            }
            voice = next;
          }
        }
        flags &= static_cast<uint8_t>(~0x0Fu);
        bus_.write8(t, flags);
      }

      // MPlayMain's triangle LFO is clocked once per track tick. It advances
      // an 8-bit phase accumulator, applies the configured delay, and stores
      // the signed modM value used by TrkVolPitSet.
      const uint8_t trackWait = bus_.read8(t + 1u);
      const unsigned lfoSpeed = bus_.read8(t + 0x19u);
      const unsigned modDepth = bus_.read8(t + 0x17u);
      if (trackWait != 0u && lfoSpeed != 0u && modDepth != 0u) {
        uint8_t delayCounter = bus_.read8(t + 0x1Cu);
        if (delayCounter != 0u) {
          bus_.write8(t + 0x1Cu, static_cast<uint8_t>(delayCounter - 1u));
        } else {
          const uint8_t phase = static_cast<uint8_t>(
              bus_.read8(t + 0x1Au) + lfoSpeed);
          bus_.write8(t + 0x1Au, phase);
          const int wave = phase < 0x40u
                               ? static_cast<int>(phase)
                               : 0x80 - static_cast<int>(phase);
          const int modM = static_cast<int8_t>(static_cast<uint8_t>(
              (static_cast<int>(modDepth) * wave) >> 6));
          const int previousMod = static_cast<int8_t>(bus_.read8(t + 0x16u));
          if (modM != previousMod) {
            bus_.write8(t + 0x16u, static_cast<uint8_t>(modM));
            const uint8_t modType = bus_.read8(t + 0x18u);
            uint32_t channel = bus_.read32(t + 0x20u);
            while (validRam(channel, 0x40u)) {
              const uint32_t next = bus_.read32(channel + 0x34u);
              if ((bus_.read8(channel) & 0xD7u) != 0u) {
              int volume = static_cast<int>(
                  (static_cast<unsigned>(bus_.read8(t + 0x12u)) *
                   bus_.read8(t + 0x13u)) >> 5u);
              volume = (volume * bus_.read16(player + 0x28u)) >> 8u;
              if (modType == 1u)
                volume = (volume * (modM + 128)) >> 7;
              int pan = 2 * static_cast<int8_t>(bus_.read8(t + 0x14u)) +
                        static_cast<int8_t>(bus_.read8(t + 0x15u));
              if (modType == 2u) pan += modM;
              pan = std::clamp(pan, -128, 127);
              const unsigned velocity = bus_.read8(channel + 0x12u);
              const unsigned right = static_cast<unsigned>(std::clamp(
                  ((pan + 128) * volume) >> 8, 0, 255));
              const unsigned left = static_cast<unsigned>(std::clamp(
                  ((127 - pan) * volume) >> 8, 0, 255));
              bus_.write8(t + 0x10u, static_cast<uint8_t>(right));
              bus_.write8(t + 0x11u, static_cast<uint8_t>(left));
              bus_.write8(channel + 2u, static_cast<uint8_t>(
                  (right * velocity) / 127u));
              bus_.write8(channel + 3u, static_cast<uint8_t>(
                  (left * velocity) / 127u));

              if (modType == 0u) {
                const int bend =
                    static_cast<int8_t>(bus_.read8(t + 0x0Eu)) *
                    static_cast<int>(bus_.read8(t + 0x0Fu));
                const int pitch =
                    (static_cast<int8_t>(bus_.read8(t + 0x0Cu)) + bend) * 4 +
                    static_cast<int8_t>(bus_.read8(t + 0x0Au)) * 256 +
                    static_cast<int8_t>(bus_.read8(t + 0x0Bu)) * 256 +
                    static_cast<int8_t>(bus_.read8(t + 0x0Du)) + modM * 16;
                const int keyM =
                    pitch >= 0 ? pitch / 256 : -((-pitch + 255) / 256);
                const uint8_t pitM = static_cast<uint8_t>(pitch);
                bus_.write8(t + 8u, static_cast<uint8_t>(keyM));
                bus_.write8(t + 9u, pitM);
                const uint32_t wave = bus_.read32(channel + 0x24u);
                if (validReadable(wave, 16u)) {
                  const int adjustedKey = std::max(
                      0, static_cast<int>(bus_.read8(channel + 8u)) + keyM);
                  bus_.write32(channel + 0x20u,
                               midiKeyToFrequency(bus_.read32(wave + 4u),
                                                  adjustedKey, pitM));
                }
              }
              }
              channel = next;
            }
          }
        }
      }

      uint32_t activeChannel = bus_.read32(t + 0x20u);
      while (validRam(activeChannel, 0x40u)) {
        const uint32_t next = bus_.read32(activeChannel + 0x34u);
        const uint8_t channelStatus = bus_.read8(activeChannel);
        if ((channelStatus & 0xD7u) == 0u) {
          const uint32_t previous = bus_.read32(activeChannel + 0x30u);
          if (validRam(previous, 0x40u))
            bus_.write32(previous + 0x34u, next);
          else
            bus_.write32(t + 0x20u, next);
          if (validRam(next, 0x40u))
            bus_.write32(next + 0x30u, previous);
          bus_.write32(activeChannel + 0x2Cu, 0u);
          bus_.write32(activeChannel + 0x30u, 0u);
          bus_.write32(activeChannel + 0x34u, 0u);
        } else {
          uint8_t gate = bus_.read8(activeChannel + 0x10u);
          if (gate != 0u) {
            --gate;
            bus_.write8(activeChannel + 0x10u, gate);
            if (gate == 0u)
              bus_.write8(activeChannel, static_cast<uint8_t>(
                  channelStatus | 0x40u));
          }
        }
        activeChannel = next;
      }
      uint8_t wait = bus_.read8(t + 1u);
      if (wait) { bus_.write8(t + 1u, static_cast<uint8_t>(wait - 1u)); continue; }
      if (!validReadable(pc, 1u)) { bus_.write8(t, 0u); continue; }
      bool yielded = false;
      for (unsigned budget = 0; budget < 96u && !yielded; ++budget) {
        if (!validReadable(pc, 1u)) { flags = 0u; break; }
        uint8_t op = bus_.read8(pc++);
        if (op < 0x80u) {
          op = bus_.read8(t + 7u);
          if (op < 0xBDu) { flags = 0u; break; }
          --pc; // Running-status data is consumed by the command handler.
        } else if (op >= 0xBDu) {
          bus_.write8(t + 7u, op);
        }
        if (op >= 0x80u && op <= 0xB0u) {
          const unsigned wait = op == 0x80u
                                    ? 0u
                                    : clocks[std::min<unsigned>(op - 0x81u, 47u)];
          bus_.write8(t + 1u, static_cast<uint8_t>(wait == 0u ? 0u : wait - 1u));
          yielded = wait != 0u;
        } else if (op == 0xB1u || (op >= 0xB6u && op <= 0xB8u) ||
                   op == 0xC6u || op == 0xC7u ||
                   (op >= 0xC9u && op <= 0xCBu)) {
          uint32_t channel = bus_.read32(t + 0x20u);
          while (validRam(channel, 0x40u)) {
            const uint32_t next = bus_.read32(channel + 0x34u);
            bus_.write8(channel, 0u);
            bus_.write32(channel + 0x2Cu, 0u);
            bus_.write32(channel + 0x30u, 0u);
            bus_.write32(channel + 0x34u, 0u);
            channel = next;
          }
          bus_.write32(t + 0x20u, 0u);
          flags = 0u;
          yielded = true;
        } else if (op == 0xB2u || op == 0xB3u) {
          if (!validReadable(pc, 4u)) { flags = 0u; break; }
          const uint32_t target = bus_.read32(pc);
          pc += 4u;
          if (!validReadable(target, 1u)) { flags = 0u; break; }
          if (op == 0xB2u) {
            pc = target;
          } else {
            const unsigned depth = bus_.read8(t + 2u);
            if (depth >= 3u) { flags = 0u; break; }
            bus_.write32(t + 0x44u + depth * 4u, pc);
            bus_.write8(t + 2u, static_cast<uint8_t>(depth + 1u));
            pc = target;
          }
        } else if (op == 0xB4u) {
          const unsigned depth = bus_.read8(t + 2u);
          if (depth != 0u) {
            pc = bus_.read32(t + 0x44u + (depth - 1u) * 4u);
            bus_.write8(t + 2u, static_cast<uint8_t>(depth - 1u));
          }
        } else if (op == 0xB5u) {
          if (!validReadable(pc, 5u)) { flags = 0u; break; }
          const uint8_t repeats = bus_.read8(pc);
          const uint32_t target = bus_.read32(pc + 1u);
          if (!validReadable(target, 1u)) { flags = 0u; break; }
          if (repeats == 0u) {
            pc = target;
          } else {
            const uint8_t current = static_cast<uint8_t>(bus_.read8(t + 3u) + 1u);
            if (current < repeats) {
              bus_.write8(t + 3u, current);
              pc = target;
            } else {
              bus_.write8(t + 3u, 0u);
              pc += 5u;
            }
          }
        } else if (op == 0xB9u) { // MEMACC
          if (!validReadable(pc, 3u)) { flags = 0u; break; }
          const uint8_t operation = bus_.read8(pc++);
          const uint8_t offset = bus_.read8(pc++);
          const uint8_t value = bus_.read8(pc++);
          const uint32_t mem = bus_.read32(player + 0x18u);
          const bool indirect = (operation >= 3u && operation <= 5u) ||
                                (operation >= 12u && operation <= 17u);
          if (operation > 17u || !validRam(mem, 16u) || offset >= 16u ||
              (indirect && value >= 16u)) {
            flags = 0u;
            break;
          }
          const uint8_t current = bus_.read8(mem + offset);
          const uint8_t operand = indirect ? bus_.read8(mem + value) : value;
          if (operation <= 5u) {
            const uint8_t result =
                operation == 0u || operation == 3u
                    ? operand
                    : operation == 1u || operation == 4u
                          ? static_cast<uint8_t>(current + operand)
                          : static_cast<uint8_t>(current - operand);
            bus_.write8(mem + offset, result);
          } else {
            if (!validReadable(pc, 4u)) { flags = 0u; break; }
            const uint32_t target = bus_.read32(pc);
            const bool condition =
                operation == 6u || operation == 12u ? current == operand
                : operation == 7u || operation == 13u ? current != operand
                : operation == 8u || operation == 14u ? current > operand
                : operation == 9u || operation == 15u ? current >= operand
                : operation == 10u || operation == 16u ? current <= operand
                                                       : current < operand;
            if (condition) {
              if (!validReadable(target, 1u)) { flags = 0u; break; }
              pc = target;
            } else {
              pc += 4u;
            }
          }
        } else if (op == 0xBAu) { // PRIO
          if (!validReadable(pc, 1u)) { flags = 0u; break; }
          bus_.write8(t + 0x1Du, bus_.read8(pc++));
        } else if (op == 0xBBu) { // TEMPO
          if (!validReadable(pc, 1u)) { flags = 0u; break; }
          tempoD = static_cast<uint32_t>(bus_.read8(pc++)) * 2u;
          bus_.write16(player + 0x1Cu, static_cast<uint16_t>(tempoD));
          bus_.write16(player + 0x20u, static_cast<uint16_t>(
              std::max<uint32_t>(1u, (tempoD * tempoU) >> 8u)));
        } else if (op == 0xBCu) { // KEYSH
          if (!validReadable(pc, 1u)) { flags = 0u; break; }
          bus_.write8(t + 0x0Au, bus_.read8(pc++));
          flags |= 0x0Cu;
        } else if (op == 0xBDu) { // VOICE
          if (!validReadable(pc, 1u) || !validReadable(toneTable, 12u)) {
            flags = 0u;
            break;
          }
          const unsigned voiceIndex = bus_.read8(pc++);
          const uint32_t tone = toneTable + voiceIndex * 12u;
          if (!validReadable(tone, 12u)) { flags = 0u; break; }
          bus_.write32(t + 0x24u, bus_.read32(tone));
          bus_.write32(t + 0x28u, bus_.read32(tone + 4u));
          bus_.write32(t + 0x2Cu, bus_.read32(tone + 8u));
        } else if (op == 0xBEu || op == 0xBFu ||
                   (op >= 0xC0u && op <= 0xC5u) || op == 0xC8u) {
          if (!validReadable(pc, 1u)) { flags = 0u; break; }
          const uint8_t value = bus_.read8(pc++);
          if (op == 0xBEu) {
            bus_.write8(t + 0x12u, value);
            flags |= 0x03u;
          } else if (op == 0xBFu) {
            bus_.write8(t + 0x14u, static_cast<uint8_t>(value - 64u));
            flags |= 0x03u;
          } else if (op == 0xC0u) {
            bus_.write8(t + 0x0Eu, static_cast<uint8_t>(value - 64u));
            flags |= 0x0Cu;
          } else if (op == 0xC1u) {
            bus_.write8(t + 0x0Fu, value);
            flags |= 0x0Cu;
          } else if (op == 0xC2u) { // LFOS
            bus_.write8(t + 0x19u, value);
            if (value == 0u) {
              bus_.write8(t + 0x1Au, 0u);
              bus_.write8(t + 0x16u, 0u);
              flags |= bus_.read8(t + 0x18u) == 0u ? 0x0Cu : 0x03u;
            }
          } else if (op == 0xC3u) { // LFODL
            bus_.write8(t + 0x1Bu, value);
          } else if (op == 0xC4u) { // MOD
            bus_.write8(t + 0x17u, value);
            if (value == 0u) {
              bus_.write8(t + 0x1Au, 0u);
              bus_.write8(t + 0x16u, 0u);
              flags |= bus_.read8(t + 0x18u) == 0u ? 0x0Cu : 0x03u;
            }
          } else if (op == 0xC5u) { // MODT
            if (bus_.read8(t + 0x18u) != value) {
              bus_.write8(t + 0x18u, value);
              flags |= 0x0Fu;
            }
          } else if (op == 0xC8u) { // TUNE
            bus_.write8(t + 0x0Cu, static_cast<uint8_t>(value - 64u));
            flags |= 0x0Cu;
          }
        } else if (op == 0xCCu) { // PORT
          if (!validReadable(pc, 2u)) { flags = 0u; break; }
          const uint8_t offset = bus_.read8(pc++);
          const uint8_t value = bus_.read8(pc++);
          if (offset < 0x40u) bus_.write8(0x04000060u + offset, value);
        } else if (op == 0xCDu) { // XCMD
          if (!validReadable(pc, 1u)) { flags = 0u; break; }
          const uint8_t sub = bus_.read8(pc++);
          if (sub >= 14u) {
            flags = 0u;
            yielded = true;
            break;
          }
          const unsigned args =
              (sub == 1u || sub == 13u) ? 4u
              : sub == 12u ? 2u
              : (sub == 0u || sub == 3u) ? 0u
                                         : 1u;
          if (!validReadable(pc, args)) { flags = 0u; break; }
          switch (sub) {
            case 0u:
            case 3u: {
              uint32_t channel = bus_.read32(t + 0x20u);
              while (validRam(channel, 0x40u)) {
                const uint32_t next = bus_.read32(channel + 0x34u);
                bus_.write8(channel, 0u);
                bus_.write32(channel + 0x2Cu, 0u);
                bus_.write32(channel + 0x30u, 0u);
                bus_.write32(channel + 0x34u, 0u);
                channel = next;
              }
              bus_.write32(t + 0x20u, 0u);
              flags = 0u;
              yielded = true;
              break;
            }
            case 1u: bus_.write32(t + 0x28u, bus_.read32(pc)); break; // WAVE
            case 2u: bus_.write8(t + 0x24u, bus_.read8(pc)); break; // TYPE
            case 4u: bus_.write8(t + 0x2Cu, bus_.read8(pc)); break; // ATTA
            case 5u: bus_.write8(t + 0x2Du, bus_.read8(pc)); break; // DECA
            case 6u: bus_.write8(t + 0x2Eu, bus_.read8(pc)); break; // SUST
            case 7u: bus_.write8(t + 0x2Fu, bus_.read8(pc)); break; // RELE
            case 8u: bus_.write8(t + 0x1Eu, bus_.read8(pc)); break; // IECV
            case 9u: bus_.write8(t + 0x1Fu, bus_.read8(pc)); break; // IECL
            case 10u: bus_.write8(t + 0x26u, bus_.read8(pc)); break; // LENG
            case 11u: bus_.write8(t + 0x27u, bus_.read8(pc)); break; // SWEE
            case 12u: {
              const uint16_t waitLength = bus_.read16(pc);
              const uint16_t timer = bus_.read16(t + 0x3Au);
              if (timer < waitLength) {
                bus_.write16(t + 0x3Au, static_cast<uint16_t>(timer + 1u));
                bus_.write8(t + 1u, 1u);
                pc -= args + 2u;
                yielded = true;
              } else {
                bus_.write16(t + 0x3Au, 0u);
              }
              break;
            }
            case 13u: bus_.write32(t + 0x3Cu, bus_.read32(pc)); break;
            default: break;
          }
          pc += args;
        } else if (op == 0xCEu) { // EOT
          uint8_t key = bus_.read8(t + 5u);
          if (validReadable(pc, 1u) && bus_.read8(pc) < 0x80u)
            key = bus_.read8(pc++);
          bus_.write8(t + 5u, key);
          uint32_t channel = bus_.read32(t + 0x20u);
          while (validRam(channel, 0x40u)) {
            const uint32_t next = bus_.read32(channel + 0x34u);
            const uint8_t channelStatus = bus_.read8(channel);
            if ((channelStatus & 0x83u) != 0u &&
                (channelStatus & 0x40u) == 0u &&
                bus_.read8(channel + 0x11u) == key) {
              bus_.write8(channel, static_cast<uint8_t>(channelStatus | 0x40u));
              break;
            }
            channel = next;
          }
        } else if (op >= 0xCFu) { // Note / TIE
          uint8_t key = bus_.read8(t + 5u);
          uint8_t velocity = bus_.read8(t + 6u);
          unsigned gateTime = op == 0xCFu
                                  ? 0u
                                  : clocks[std::min<unsigned>(op - 0xD0u, 47u)];
          if (validReadable(pc, 1u) && bus_.read8(pc) < 0x80u) key = bus_.read8(pc++);
          if (validReadable(pc, 1u) && bus_.read8(pc) < 0x80u) velocity = bus_.read8(pc++);
          // TIE (0xCF) has no gate-time operand. In particular, do not
          // consume the next running-status note's key as a gate extension.
          if (op != 0xCFu && validReadable(pc, 1u) &&
              bus_.read8(pc) < 0x80u)
            gateTime += bus_.read8(pc++);
          gateTime = std::min<unsigned>(gateTime, 255u);
          bus_.write8(t + 4u, static_cast<uint8_t>(gateTime));
          bus_.write8(t + 5u, key);
          bus_.write8(t + 6u, velocity);
          const uint32_t wave = bus_.read32(t + 0x28u);
          if (validReadable(wave, 16u)) {
            uint32_t channel = 0u;
            uint32_t stealCandidate = 0u;
            int stealScore = std::numeric_limits<int>::max();
            const unsigned channelCount =
                std::min<unsigned>(bus_.read8(area + 6u), 12u);
            for (unsigned v = 0; v < channelCount; ++v) {
              const uint32_t candidate = area + 0x50u + v * 0x40u;
              const uint8_t candidateStatus = bus_.read8(candidate);
              if ((candidateStatus & 0xD7u) == 0u) {
                channel = candidate;
                break;
              }
              const int priority = bus_.read8(candidate + 0x13u);
              const int score = priority - ((candidateStatus & 0x40u) ? 256 : 0);
              if (score < stealScore) {
                stealScore = score;
                stealCandidate = candidate;
              }
            }
            if (channel == 0u) channel = stealCandidate;
            if (channel != 0u) {
              const uint32_t previous = bus_.read32(channel + 0x30u);
              const uint32_t next = bus_.read32(channel + 0x34u);
              const uint32_t owner = bus_.read32(channel + 0x2Cu);
              if (validRam(previous, 0x40u))
                bus_.write32(previous + 0x34u, next);
              else if (validRam(owner, 0x50u))
                bus_.write32(owner + 0x20u, next);
              if (validRam(next, 0x40u))
                bus_.write32(next + 0x30u, previous);
              bus_.write32(channel + 0x2Cu, 0u);
              bus_.write32(channel + 0x30u, 0u);
              bus_.write32(channel + 0x34u, 0u);
            }

            if (channel != 0u) {
            int mixedVolume = static_cast<int>(
                (static_cast<unsigned>(bus_.read8(t + 0x12u)) *
                 bus_.read8(t + 0x13u)) >> 5u);
            mixedVolume = (mixedVolume * bus_.read16(player + 0x28u)) >> 8u;
            const unsigned modType = bus_.read8(t + 0x18u);
            const int modValue = static_cast<int8_t>(bus_.read8(t + 0x16u));
            if (modType == 1u)
              mixedVolume = (mixedVolume * (modValue + 128)) >> 7;
            int mixedPan = 2 * static_cast<int8_t>(bus_.read8(t + 0x14u)) +
                           static_cast<int8_t>(bus_.read8(t + 0x15u));
            if (modType == 2u) mixedPan += modValue;
            mixedPan = std::clamp(mixedPan, -128, 127);
            const unsigned rightBase = static_cast<unsigned>(std::clamp(
                ((mixedPan + 128) * mixedVolume) >> 8, 0, 255));
            const unsigned leftBase = static_cast<unsigned>(std::clamp(
                ((127 - mixedPan) * mixedVolume) >> 8, 0, 255));
            bus_.write8(t + 0x10u, static_cast<uint8_t>(rightBase));
            bus_.write8(t + 0x11u, static_cast<uint8_t>(leftBase));
            const int velocityScale = std::min<int>(velocity, 127);
            const unsigned right = (rightBase * velocityScale) / 127u;
            const unsigned left = (leftBase * velocityScale) / 127u;

            const int bend = static_cast<int8_t>(bus_.read8(t + 0x0Eu)) *
                             static_cast<int>(bus_.read8(t + 0x0Fu));
            const int pitch =
                (static_cast<int8_t>(bus_.read8(t + 0x0Cu)) + bend) * 4 +
                static_cast<int8_t>(bus_.read8(t + 0x0Au)) * 256 +
                static_cast<int8_t>(bus_.read8(t + 0x0Bu)) * 256 +
                static_cast<int8_t>(bus_.read8(t + 0x0Du)) +
                (modType == 0u ? modValue * 16 : 0);
            const int keyShift = pitch >= 0
                                     ? pitch / 256
                                     : -((-pitch + 255) / 256);
            const uint8_t fineAdjust = static_cast<uint8_t>(pitch);
            const int adjustedKey = std::max(0, static_cast<int>(key) + keyShift);
            bus_.write8(t + 8u, static_cast<uint8_t>(keyShift));
            bus_.write8(t + 9u, fineAdjust);
            const uint32_t waveFrequency = bus_.read32(wave + 4u);
            const uint32_t frequency =
                midiKeyToFrequency(waveFrequency, adjustedKey, fineAdjust);

            bus_.write8(t + 0x1Cu, bus_.read8(t + 0x1Bu));
            if (bus_.read8(t + 0x1Cu) != 0u) {
              bus_.write8(t + 0x1Au, 0u);
              bus_.write8(t + 0x16u, 0u);
            }
            bus_.write8(channel, 0x80u);
            bus_.write8(channel + 1u, bus_.read8(t + 0x24u));
            bus_.write8(channel + 2u, static_cast<uint8_t>(right));
            bus_.write8(channel + 3u, static_cast<uint8_t>(left));
            bus_.write8(channel + 4u, bus_.read8(t + 0x2Cu));
            bus_.write8(channel + 5u, bus_.read8(t + 0x2Du));
            bus_.write8(channel + 6u, bus_.read8(t + 0x2Eu));
            bus_.write8(channel + 7u, bus_.read8(t + 0x2Fu));
            bus_.write8(channel + 8u, key);
            bus_.write8(channel + 9u, 0u);
            bus_.write8(channel + 0x0Au, 0u);
            bus_.write8(channel + 0x0Bu, 0u);
            bus_.write8(channel + 0x0Eu, 0u);
            bus_.write8(channel + 0x0Fu, 0u);
            bus_.write8(channel + 0x0Cu, bus_.read8(t + 0x1Eu));
            bus_.write8(channel + 0x0Du, bus_.read8(t + 0x1Fu));
            bus_.write8(channel + 0x10u, static_cast<uint8_t>(gateTime));
            bus_.write8(channel + 0x11u, key);
            bus_.write8(channel + 0x12u, velocity);
            const unsigned channelPriority = std::min<unsigned>(
                255u, static_cast<unsigned>(bus_.read8(player + 9u)) +
                          bus_.read8(t + 0x1Du));
            bus_.write8(channel + 0x13u, static_cast<uint8_t>(channelPriority));
            bus_.write8(channel + 0x14u, 0u);
            bus_.write32(channel + 0x18u, bus_.read32(t + 0x3Cu));
            bus_.write32(channel + 0x1Cu, 0u);
            bus_.write32(channel + 0x20u, frequency);
            bus_.write32(channel + 0x24u, wave);
            bus_.write32(channel + 0x28u, wave + 16u);
            const uint32_t oldHead = bus_.read32(t + 0x20u);
            bus_.write32(channel + 0x2Cu, t);
            bus_.write32(channel + 0x30u, 0u);
            bus_.write32(channel + 0x34u,
                         validRam(oldHead, 0x40u) ? oldHead : 0u);
            if (validRam(oldHead, 0x40u))
              bus_.write32(oldHead + 0x30u, channel);
            bus_.write32(t + 0x20u, channel);
            flags &= 0xF0u;
            }
        } else {
          flags = 0u;
          break;
        }

      }
      bus_.write32(t + 0x40u, pc);
      bus_.write8(t, flags);
      }
    }

    uint16_t fadeInterval = bus_.read16(player + 0x24u);
    if (fadeInterval) {
      uint16_t fadeCounter = bus_.read16(player + 0x26u);
      if (fadeCounter) --fadeCounter;
      if (!fadeCounter) {
        fadeCounter = fadeInterval;
        uint16_t fade = bus_.read16(player + 0x28u);
        fade = fade > 16u ? static_cast<uint16_t>(fade - 16u) : 0u;
        bus_.write16(player + 0x28u, fade);
        if (!fade) {
          for (unsigned n = 0; n < count; ++n) {
            const uint32_t t = tracks + n * 0x50u;
            uint32_t channel = bus_.read32(t + 0x20u);
            while (validRam(channel, 0x40u)) {
              const uint32_t next = bus_.read32(channel + 0x34u);
              bus_.write8(channel, 0u);
              bus_.write32(channel + 0x2Cu, 0u);
              bus_.write32(channel + 0x30u, 0u);
              bus_.write32(channel + 0x34u, 0u);
              channel = next;
            }
            bus_.write32(t + 0x20u, 0u);
            bus_.write8(t, 0u);
          }
          bus_.write16(player + 0x24u, 0u);
          bus_.write32(player + 0x04u,
                       bus_.read32(player + 0x04u) | 0x80000000u);
        } else {
          for (unsigned n = 0; n < count; ++n) {
            const uint32_t t = tracks + n * 0x50u;
            bus_.write8(t, static_cast<uint8_t>(bus_.read8(t) | 0x03u));
          }
        }
      }
      bus_.write16(player + 0x26u, fadeCounter);
    }
  }
  }
}

void GBABios::soundDriverMain() {
  constexpr uint32_t kIdentity = 0x68736D53u;
  constexpr uint32_t kSoundAreaSize = 0x0FB0u;
  constexpr uint32_t kVoiceBase = 0x50u;
  constexpr uint32_t kVoiceStride = 0x40u;
  constexpr uint32_t kBufferA = 0x350u;
  constexpr uint32_t kBufferB = 0x980u;
  constexpr uint32_t kBufferBytes = 0x630u;
  const uint32_t area = bus_.read32(0x03007FF0u);
  const bool inEwram = area >= 0x02000000u &&
                       area <= 0x02040000u - kSoundAreaSize;
  const bool inIwram = area >= 0x03000000u &&
                       area <= 0x03008000u - kSoundAreaSize;
  if ((!inEwram && !inIwram) || bus_.read32(area) != kIdentity) return;

  // SoundDriverMain uses the identity word as a re-entrancy lock.
  bus_.write32(area, kIdentity + 1u);
  musicPlayerMain();
  const unsigned samples = std::min<unsigned>(bus_.read32(area + 0x10u),
                                               kBufferBytes / 2u);
  const unsigned period = std::max<unsigned>(1u, bus_.read8(area + 0x0Bu));
  const unsigned counter = bus_.read8(area + 0x04u) % period;
  const unsigned bufferOffset = counter * samples;
  if (samples == 0u || bufferOffset + samples > kBufferBytes) {
    bus_.write32(area, kIdentity);
    return;
  }

  std::array<int32_t, 704> left{};
  std::array<int32_t, 704> right{};
  const unsigned voices = std::min<unsigned>(bus_.read8(area + 0x06u), 12u);
  const unsigned master = std::min<unsigned>(bus_.read8(area + 0x07u), 15u);

  for (unsigned index = 0; index < voices; ++index) {
    const uint32_t voice = area + kVoiceBase + index * kVoiceStride;
    uint8_t status = bus_.read8(voice);
    if ((status & 0xD7u) == 0u) continue;

    // WaveData and SoundChannel follow the M4A ABI. In particular,
    // SoundChannel+0x18 is the remaining sample count, +0x1C is the
    // 23-bit fractional phase, and +0x28 is the current sample pointer.
    const uint32_t wave = bus_.read32(voice + 0x24u);
    uint32_t count = bus_.read32(voice + 0x18u);
    uint32_t phase = bus_.read32(voice + 0x1Cu) & 0x7FFFFFu;
    uint32_t samplePointer = bus_.read32(voice + 0x28u);
    const uint32_t frequency = bus_.read32(voice + 0x20u);
    if (wave < 0x02000000u || wave > 0x0DFFFFF0u) {
      bus_.write8(voice, 0u);
      continue;
    }
    const uint8_t waveFlags = bus_.read8(wave + 3u);
    const uint32_t loopStart = bus_.read32(wave + 8u);
    const uint32_t sampleLength = bus_.read32(wave + 12u);
    const uint64_t sampleEnd = uint64_t{wave} + 0x10u + sampleLength;
    const uint32_t waveData = wave + 0x10u;
    if (sampleEnd > 0x0E000000ull || sampleLength == 0u ||
        sampleLength > 0x01000000u || loopStart > sampleLength ||
        (samplePointer < waveData || samplePointer > sampleEnd)) {
      bus_.write8(voice, 0u);
      continue;
    }

    // SoundMain consumes START exactly once, initializes the envelope and
    // converts the track's sample offset into a pointer plus remaining count.
    if (status & 0x80u) {
      if (status & 0x40u) {
        bus_.write8(voice, 0u);
        continue;
      }
      if (count > sampleLength) {
        bus_.write8(voice, 0u);
        continue;
      }
      samplePointer = waveData + count;
      count = sampleLength - count;
      phase = 0u;
      status = 0x03u;
      if (waveFlags & 0xC0u) status |= 0x10u;
    }

    unsigned envelope = bus_.read8(voice + 0x09u);
    const unsigned attack = bus_.read8(voice + 0x04u);
    const unsigned decay = bus_.read8(voice + 0x05u);
    const unsigned sustain = bus_.read8(voice + 0x06u);
    const unsigned release = bus_.read8(voice + 0x07u);
    const unsigned pseudoEchoVolume = bus_.read8(voice + 0x0Cu);
    if (status & 0x04u) {
      unsigned echoLength = static_cast<uint8_t>(bus_.read8(voice + 0x0Du) - 1u);
      bus_.write8(voice + 0x0Du, static_cast<uint8_t>(echoLength));
      if (echoLength == 0u) status = 0u;
    } else if (status & 0x40u) {
      envelope = (envelope * release) >> 8u;
      if (envelope <= pseudoEchoVolume) {
        envelope = pseudoEchoVolume;
        if (envelope == 0u)
          status = 0u;
        else
          status |= 0x04u;
      }
    } else if ((status & 0x03u) == 0x02u) {
      envelope = (envelope * decay) >> 8u;
      if (envelope <= sustain) {
        envelope = sustain;
        if (envelope == 0u) {
          envelope = pseudoEchoVolume;
          if (envelope == 0u)
            status = 0u;
          else
            status |= 0x04u;
        } else {
          status = static_cast<uint8_t>((status & 0xFCu) | 0x01u);
        }
      }
    } else if ((status & 0x03u) == 0x03u) {
      envelope += attack;
      if (envelope >= 255u) {
        envelope = 255u;
        status = static_cast<uint8_t>((status & 0xFCu) | 0x02u);
      }
    }

    bus_.write8(voice + 0x09u, static_cast<uint8_t>(envelope));
    bus_.write8(voice, status);
    if (status == 0u) {
      bus_.write8(voice + 0x0Au, 0u);
      bus_.write8(voice + 0x0Bu, 0u);
      continue;
    }

    // M4A derives the two envelope gains from the master volume and the
    // channel's independent right/left volume fields.
    const unsigned masterScale =
        ((static_cast<unsigned>(master) + 1u) * envelope) >> 4u;
    const unsigned gainRight =
        (static_cast<unsigned>(bus_.read8(voice + 0x02u)) * masterScale) >> 8u;
    const unsigned gainLeft =
        (static_cast<unsigned>(bus_.read8(voice + 0x03u)) * masterScale) >> 8u;
    bus_.write8(voice + 0x0Au, static_cast<uint8_t>(gainRight));
    bus_.write8(voice + 0x0Bu, static_cast<uint8_t>(gainLeft));

    const uint32_t divFrequency =
        std::max<uint32_t>(1u, bus_.read32(area + 0x18u));
    const uint8_t channelType = bus_.read8(voice + 1u);
    const uint64_t step = (channelType & 0x08u) != 0u
                              ? 0x800000u
                              : static_cast<uint64_t>(divFrequency) * frequency;
    const bool looping = (status & 0x10u) != 0u &&
                         loopStart < sampleLength;
    const uint32_t loopLength = looping ? sampleLength - loopStart : 0u;
    if (count == 0u && !looping) {
      bus_.write8(voice, 0u);
      continue;
    }

    for (unsigned sample = 0; sample < samples; ++sample) {
      if (count == 0u) {
        if (!looping || loopLength == 0u) {
          status = 0u;
          break;
        }
        samplePointer = waveData + loopStart;
        count = loopLength;
      }
      const int32_t current = static_cast<int8_t>(bus_.read8(samplePointer));
      int32_t next = current;
      if (count > 1u)
        next = static_cast<int8_t>(bus_.read8(samplePointer + 1u));
      else if (looping)
        next = static_cast<int8_t>(bus_.read8(waveData + loopStart));
      const int32_t pcm = current +
          static_cast<int32_t>((static_cast<int64_t>(phase) * (next - current)) >> 23u);
      left[sample] += (pcm * static_cast<int32_t>(gainLeft)) / 256;
      right[sample] += (pcm * static_cast<int32_t>(gainRight)) / 256;

      const uint64_t accumulated = static_cast<uint64_t>(phase) + step;
      uint64_t advance = accumulated >> 23u;
      phase = static_cast<uint32_t>(accumulated & 0x7FFFFFu);
      while (advance != 0u) {
        if (advance < count) {
          samplePointer += static_cast<uint32_t>(advance);
          count -= static_cast<uint32_t>(advance);
          advance = 0u;
        } else {
          advance -= count;
          if (!looping || loopLength == 0u) {
            count = 0u;
            status = 0u;
            break;
          }
          samplePointer = waveData + loopStart;
          count = loopLength;
          if (advance >= count) {
            advance %= count;
          }
        }
      }
      if (status == 0u) break;
    }
    bus_.write8(voice, status);
    bus_.write32(voice + 0x18u, count);
    bus_.write32(voice + 0x1Cu, phase);
    bus_.write32(voice + 0x28u, samplePointer);
  }

  for (unsigned sample = 0; sample < samples; ++sample) {
    const auto clampPcm = [](int32_t value) {
      return static_cast<uint8_t>(static_cast<int8_t>(
          std::clamp(value, -128, 127)));
    };
    // M4A's first PCM buffer carries the right gain, the second the left.
    bus_.write8(area + kBufferA + bufferOffset + sample,
                clampPcm(right[sample]));
    bus_.write8(area + kBufferB + bufferOffset + sample,
                clampPcm(left[sample]));
  }
  bus_.write32(area, kIdentity);
}

void GBABios::soundDriverInit(uint32_t soundArea) {
  constexpr uint32_t kSoundAreaSize = 0x0FB0u;
  const bool inEwram = soundArea >= 0x02000000u &&
                       soundArea <= 0x02040000u - kSoundAreaSize;
  const bool inIwram = soundArea >= 0x03000000u &&
                       soundArea <= 0x03008000u - kSoundAreaSize;
  if ((soundArea & 3u) != 0 || (!inEwram && !inIwram)) return;

  // SoundArea is caller-owned RAM. The BIOS driver ABI reserves 0xFB0 bytes.
  for (uint32_t offset = 0; offset < kSoundAreaSize; offset += 4u)
    bus_.write32(soundArea + offset, 0);
  bus_.write32(0x03007FF0u, soundArea);
  bus_.write8(soundArea + 0x06u, 8u);
  bus_.write8(soundArea + 0x07u, 15u);
  bus_.write8(soundArea + 0x08u, 4u);
  bus_.write8(soundArea + 0x0Bu, 1u);
  bus_.write32(soundArea + 0x34u, 0x00003738u);
  bus_.write32(soundArea + 0x38u, 0x00002424u);

  bus_.write16(0x040000C4u, 4u);
  bus_.write16(0x040000C6u, 0);
  bus_.write16(0x040000D0u, 4u);
  bus_.write16(0x040000D2u, 0);
  bus_.write16(0x04000084u, 0x008Fu);
  bus_.write16(0x04000082u, 0xA90Eu);
  const uint16_t bias = bus_.read16(0x04000088u);
  bus_.write16(0x04000088u, static_cast<uint16_t>(bias | 0x4000u));
  bus_.write32(0x040000BCu, soundArea + 0x350u);
  bus_.write32(0x040000C0u, 0x040000A0u);
  bus_.write32(0x040000C8u, soundArea + 0x980u);
  bus_.write32(0x040000CCu, 0x040000A4u);
  soundDriverMode(4u << 16u);
  bus_.write32(soundArea, 0x68736D53u);  // "Smsh": initialized SoundArea.
}

void GBABios::soundDriverMode(uint32_t mode) {
  const uint32_t soundArea = bus_.read32(0x03007FF0u);
  const bool validEwram = soundArea >= 0x02000000u &&
                          soundArea <= 0x02040000u - 0xFB0u;
  const bool validIwram = soundArea >= 0x03000000u &&
                          soundArea <= 0x03008000u - 0xFB0u;
  if (!validEwram && !validIwram) return;
  if (mode & 0x80u) bus_.write8(soundArea + 0x05u, mode & 0x7Fu);
  const unsigned channelCount = (mode >> 8u) & 15u;
  if (channelCount != 0u) {
    bus_.write8(soundArea + 0x06u, static_cast<uint8_t>(channelCount));
    // The BIOS mode helper clears all twelve software voices whenever the
    // configured polyphony changes, including voices above the new limit.
    for (unsigned channel = 0; channel < 12u; ++channel)
      bus_.write8(soundArea + 0x50u + channel * 0x40u, 0u);
  }
  if ((mode >> 12u) & 15u)
    bus_.write8(soundArea + 0x07u, static_cast<uint8_t>((mode >> 12u) & 15u));
  const unsigned rateIndex = (mode >> 16u) & 15u;
  if (rateIndex != 0u && rateIndex <= 12u) {
    // BIOS PCM rate table: samples generated during one VBlank and the
    // corresponding nominal output frequency.
    static constexpr std::array<uint16_t, 12> kSamplesPerFrame{
        96u, 132u, 176u, 224u, 264u, 304u,
        352u, 448u, 528u, 608u, 672u, 704u};
    static constexpr std::array<uint32_t, 12> kSampleRates{
        5734u, 7884u, 10512u, 13379u, 15768u, 18157u,
        21024u, 26758u, 31536u, 36314u, 40137u, 42048u};
    bus_.write8(soundArea + 0x08u, static_cast<uint8_t>(rateIndex));
    bus_.write32(soundArea + 0x10u, kSamplesPerFrame[rateIndex - 1u]);
    bus_.write32(soundArea + 0x14u, kSampleRates[rateIndex - 1u]);
    bus_.write32(soundArea + 0x18u,
                 std::max<uint32_t>(1u, 0x800000u / kSampleRates[rateIndex - 1u]));
  }
  const unsigned resolution = (mode >> 20u) & 15u;
  if (resolution >= 8u && resolution <= 11u) {
    const uint16_t bias = bus_.read16(0x04000088u);
    const uint16_t bits = static_cast<uint16_t>((11u - resolution) << 14u);
    bus_.write16(0x04000088u,
                 static_cast<uint16_t>((bias & ~0xC000u) | bits));
  }
}

void GBABios::soundDriverVSync(bool enabled) {
  const uint32_t soundArea = bus_.read32(0x03007FF0u);
  if (soundArea == 0 || bus_.read32(soundArea) != 0x68736D53u) return;
  const uint16_t control = enabled ? 0xB640u : 0u;
  bus_.write16(0x040000C6u, control);
  bus_.write16(0x040000D2u, control);
}

void GBABios::soundChannelClear() {
  const uint32_t soundArea = bus_.read32(0x03007FF0u);
  const bool validEwram = soundArea >= 0x02000000u &&
                          soundArea <= 0x02040000u - 0xFB0u;
  const bool validIwram = soundArea >= 0x03000000u &&
                          soundArea <= 0x03008000u - 0xFB0u;
  if (!validEwram && !validIwram) return;
  if (bus_.read32(soundArea) != 0x68736D53u) return;
  for (unsigned channel = 0; channel < 12u; ++channel)
    bus_.write8(soundArea + 0x50u + channel * 0x40u, 0u);
  bus_.write16(0x040000C6u, 0);
  bus_.write16(0x040000D2u, 0);
  for (uint32_t offset = 0x60u; offset <= 0x7Eu; offset += 2u)
    bus_.write16(0x04000000u + offset, 0);
  bus_.write16(0x04000082u, 0x8800u);
}

void GBABios::differenceFilter(unsigned outputWidth) {
  ARM7TDMI& cpu = bus_.cpu();
  uint32_t source = cpu.reg(0);
  const std::size_t size =
      std::min<std::size_t>(bus_.read32(source) >> 8u, kMaxOutput);
  source += 4u;
  std::vector<uint8_t> output;
  output.reserve(outputWidth == 2u ? size * 2u : size);
  if (outputWidth == 4u) {
    // Diff16's header length counts 16-bit samples, unlike the byte-oriented
    // Diff8 variants. Each source halfword produces one accumulated halfword.
    uint16_t accumulator = 0;
    for (std::size_t i = 0; i < size; ++i) {
      accumulator = static_cast<uint16_t>(accumulator + bus_.read16(source));
      source += 2u;
      output.push_back(static_cast<uint8_t>(accumulator));
      output.push_back(static_cast<uint8_t>(accumulator >> 8u));
    }
    writeBlock(cpu.reg(1), output.data(), output.size(), 2u);
    return;
  }
  uint8_t accumulator = 0;
  for (std::size_t i = 0; i < size; ++i) {
    accumulator = static_cast<uint8_t>(accumulator + bus_.read8(source++));
    output.push_back(accumulator);
    if (outputWidth == 2u) output.push_back(0);
  }
  writeBlock(cpu.reg(1), output.data(), output.size(), outputWidth);
}

void GBABios::huffman() {
  ARM7TDMI& cpu = bus_.cpu();
  uint32_t source = cpu.reg(0) & ~3u;
  const uint32_t header = bus_.read32(source);
  const unsigned symbolBits = header & 0x0Fu;
  const std::size_t outputSize =
      std::min<std::size_t>(header >> 8u, kMaxOutput);
  if ((symbolBits != 4u && symbolBits != 8u) || outputSize == 0) return;

  const unsigned treeSize =
      static_cast<unsigned>(bus_.read8(source + 4u)) * 2u + 1u;
  const uint32_t treeBase = source + 5u;
  source = treeBase + treeSize;
  uint32_t bitWord = bus_.read32(source);
  source += 4u;
  unsigned bitsRemaining = 32u;
  uint32_t nodeAddress = treeBase;
  uint32_t packed = 0;
  unsigned packedBits = 0;
  std::size_t producedBits = 0;
  while (producedBits < outputSize * 8u) {
    if (bitsRemaining == 0) {
      bitWord = bus_.read32(source);
      source += 4u;
      bitsRemaining = 32u;
    }
    const unsigned branch = bitWord >> 31u;
    bitWord <<= 1u;
    --bitsRemaining;

    const uint8_t node = bus_.read8(nodeAddress);
    const uint32_t childAddress =
        (nodeAddress & ~1u) +
        ((static_cast<uint32_t>(node & 0x3Fu) + 1u) << 1u) +
        branch;
    const bool isLeaf = (node & (branch == 0u ? 0x80u : 0x40u)) != 0;
    if (!isLeaf) {
      nodeAddress = childAddress;
      continue;
    }

    const uint32_t symbol = bus_.read8(childAddress) &
                            ((1u << symbolBits) - 1u);
    packed |= symbol << packedBits;
    packedBits += symbolBits;
    producedBits += symbolBits;
    nodeAddress = treeBase;
    if (packedBits == 32u) {
      bus_.write32(cpu.reg(1), packed);
      cpu.setReg(1, cpu.reg(1) + 4u);
      packed = 0;
      packedBits = 0;
    }
  }
  if (packedBits != 0) {
    bus_.write32(cpu.reg(1), packed);
    cpu.setReg(1, cpu.reg(1) + 4u);
  }
}

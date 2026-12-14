// Mega Drive console end to end: a hand-assembled 68000 program drives the VDP
// (registers, CRAM, VRAM, DMA from ROM), the PSG, the Z80 (code loaded through
// the bus window, started, interrupted by the frame interrupt) and the pad,
// while the 68000 counts frame interrupts in RAM. The checks then look at the
// picture, the audio, the state and the save/load round trip.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "emulators/console/sega_mega_drive/SegaMegaDrive.hh"

namespace {

int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                 \
    }                                                             \
  } while (0)

// Tiny 68000 assembler for the handful of instructions the program needs.
class Asm {
 public:
  explicit Asm(std::vector<uint8_t> &rom, std::size_t at)
      : rom_(rom), pc_(at) {}
  std::size_t pc() const { return pc_; }
  void word(uint16_t w) {
    rom_[pc_++] = static_cast<uint8_t>(w >> 8);
    rom_[pc_++] = static_cast<uint8_t>(w);
  }
  void lng(uint32_t v) {
    word(static_cast<uint16_t>(v >> 16));
    word(static_cast<uint16_t>(v));
  }
  void moveW(uint16_t imm, uint32_t addr) {  // move.w #imm,addr.l
    word(0x33FC);
    word(imm);
    lng(addr);
  }
  void moveL(uint32_t imm, uint32_t addr) {  // move.l #imm,addr.l
    word(0x23FC);
    lng(imm);
    lng(addr);
  }
  void moveB(uint8_t imm, uint32_t addr) {  // move.b #imm,addr.l
    word(0x13FC);
    word(imm);
    lng(addr);
  }

 private:
  std::vector<uint8_t> &rom_;
  std::size_t pc_;
};

constexpr uint32_t kVdpData = 0xC00000, kVdpCtrl = 0xC00004, kPsg = 0xC00011;
constexpr std::size_t kEntry = 0x200, kHandler = 0x800, kDmaData = 0x7F0;

void put(std::vector<uint8_t> &rom, std::size_t off, const char *s) {
  std::memcpy(&rom[off], s, std::strlen(s));
}

void put32(std::vector<uint8_t> &rom, std::size_t off, uint32_t v) {
  for (int i = 0; i < 4; ++i)
    rom[off + static_cast<std::size_t>(i)] =
        static_cast<uint8_t>(v >> (24 - 8 * i));
}

// Builds the test ROM. `battery` adds a header SRAM range and a write to it,
// `psg` plays a PSG tone and `fm` programs a YM2612 tone (through the Z80 area
// of the 68000 map, while it holds the Z80 bus).
std::vector<uint8_t> buildRom(const char *region, bool battery, bool psg = true,
                              bool fm = false) {
  std::vector<uint8_t> rom(0x1000, 0);
  std::memset(&rom[0x100], ' ', 0x100);
  put(rom, 0x100, "SEGA MEGA DRIVE ");
  put(rom, 0x120, "E2E TEST");
  put(rom, 0x150, "E2E TEST");
  put(rom, 0x1F0, region);
  if (battery) {
    rom[0x1B0] = 'R';
    rom[0x1B1] = 'A';
    rom[0x1B2] = 0xF8;
    rom[0x1B3] = 0x20;
    put32(rom, 0x1B4, 0x200001);
    put32(rom, 0x1B8, 0x2000FF);
  }
  put32(rom, 0x00, 0x00FFFE00);  // initial SSP
  put32(rom, 0x04, kEntry);      // initial PC
  put32(rom, 0x78, kHandler);    // level 6 (frame) interrupt vector

  Asm a(rom, kEntry);
  // VDP: display on, frame interrupt on, plane A at 0xC000, H40, increment 2.
  a.moveW(0x8164, kVdpCtrl);
  a.moveW(0x8230, kVdpCtrl);
  a.moveW(0x8407, kVdpCtrl);
  a.moveW(0x8700, kVdpCtrl);
  a.moveW(0x8C81, kVdpCtrl);
  a.moveW(0x8F02, kVdpCtrl);
  // CRAM colour 1 = red.
  a.moveL(0xC0020000, kVdpCtrl);
  a.moveW(0x000E, kVdpData);
  // Tile 1 (VRAM 0x20) = solid colour 1, name table A cell 0 = tile 1.
  a.moveL(0x40200000, kVdpCtrl);
  for (int i = 0; i < 8; ++i) a.moveL(0x11111111, kVdpData);
  a.moveL(0x40000003, kVdpCtrl);
  a.moveW(0x0001, kVdpData);
  // DMA of one word from ROM (0x7F0) to CRAM colour 2.
  a.moveW(0x8174, kVdpCtrl);  // DMA enable on top of the above
  a.moveW(0x9301, kVdpCtrl);  // length low = 1
  a.moveW(0x9400, kVdpCtrl);
  a.moveW(0x95F8, kVdpCtrl);  // source = 0x7F0 / 2
  a.moveW(0x9603, kVdpCtrl);
  a.moveW(0x9700, kVdpCtrl);  // memory-to-VDP
  a.moveL(0xC0040080, kVdpCtrl);
  // PSG: channel 0 tone, full volume.
  if (psg) {
    a.moveB(0x8E, kPsg);
    a.moveB(0x0F, kPsg);
    a.moveB(0x90, kPsg);
  }
  // Z80 program: IM 1; EI; JR $ at 0 and, at 0x38, an interrupt handler that
  // increments the byte at 0x0101 and then spins.
  a.moveW(0x0100, 0xA11100);  // bus request
  if (fm) {
    // YM2612 channel 0: algorithm 7, operator 4 audible at about 1 kHz.
    const uint8_t ym[][2] = {{0xB0, 0x07}, {0xB4, 0xC0}, {0x3C, 0x01},
                             {0x4C, 0x00}, {0x5C, 0x1F}, {0xA4, 0x2C},
                             {0xA0, 0xCE}, {0x28, 0xF0}};
    for (const auto &r : ym) {
      a.moveB(r[0], 0xA04000);
      a.moveB(r[1], 0xA04001);
    }
  }
  const uint8_t z80Main[] = {0xED, 0x56, 0xFB, 0x18, 0xFE};
  const uint8_t z80Irq[] = {0x21, 0x01, 0x01, 0x34, 0x18, 0xFE};
  for (std::size_t i = 0; i < sizeof z80Main; ++i)
    a.moveB(z80Main[i], 0xA00000 + static_cast<uint32_t>(i));
  for (std::size_t i = 0; i < sizeof z80Irq; ++i)
    a.moveB(z80Irq[i], 0xA00038 + static_cast<uint32_t>(i));
  a.moveW(0x0100, 0xA11200);  // release /RESET
  a.moveW(0x0000, 0xA11100);  // give the bus back: the Z80 starts
  // Pad port 1: TH is an output, high.
  a.moveB(0x40, 0xA10009);
  a.moveB(0x40, 0xA10003);
  if (battery) a.moveB(0x5A, 0x200001);
  a.word(0x46FC);  // move #$2000,sr: unmask interrupts
  a.word(0x2000);
  a.word(0x60FE);  // bra.s *
  CHECK(a.pc() < kDmaData);

  rom[kDmaData] = 0x00;
  rom[kDmaData + 1] = 0xE0;  // green

  // Frame interrupt: count in RAM 0xFF0000, store the pad in 0xFF0004.
  Asm h(rom, kHandler);
  h.word(0x52B9);  // addq.l #1,$FF0000
  h.lng(0x00FF0000);
  h.word(0x13F9);  // move.b $A10003,$FF0004
  h.lng(0x00A10003);
  h.lng(0x00FF0004);
  h.word(0x4E73);  // rte
  return rom;
}

nlohmann::json state(const SegaMegaDrive &c) {
  return nlohmann::json::parse(c.saveState());
}

uint32_t ramLong(const nlohmann::json &s, std::size_t off) {
  uint32_t v = 0;
  for (std::size_t i = 0; i < 4; ++i)
    v = (v << 8) | s["bus"]["ram"][off + i].get<uint32_t>();
  return v;
}

bool run(SegaMegaDrive &c, const std::vector<uint8_t> &rom) {
  return c.loadProgram(rom.data(), rom.size());
}

void testBoot() {
  SegaMegaDrive c;
  const auto rom = buildRom("U", false);
  CHECK(run(c, rom));
  CHECK(!c.isHalted());
  CHECK(!c.isPAL());
  CHECK(c.width() == 256 && c.height() == 224);  // before the program runs
  for (int i = 0; i < 3; ++i) c.stepFrame();
  CHECK(c.width() == 320 && c.height() == 224);  // H40 set by the program
  const auto s = state(c);

  // The 68000 ran the program: the frame interrupt handler counted.
  CHECK(ramLong(s, 0) >= 2);
  CHECK(s["cpu"]["sr"].get<int>() == 0x2000);

  // VDP set-up, CRAM and the DMA from ROM.
  CHECK(s["vdp"]["reg"][1].get<int>() == 0x74);
  CHECK(s["vdp"]["cram"][1].get<int>() == 0x000E);
  CHECK(s["vdp"]["cram"][2].get<int>() == 0x00E0);
  CHECK(s["vdp"]["vram"][0x20].get<int>() == 0x11);
  CHECK(s["vdp"]["vram"][0xC001].get<int>() == 0x01);

  // Z80: its code ran and the frame interrupt reached it once (it does not
  // re-enable interrupts).
  CHECK(s["bus"]["zram"][0x101].get<int>() == 1);
  CHECK(s["bus"]["busRequested"].get<bool>() == false);
  CHECK(s["bus"]["z80Reset"].get<bool>() == false);

  // Picture: a red 8x8 tile at the top left, black backdrop elsewhere.
  const uint8_t *fb = c.framebuffer();
  CHECK(fb[0] == 239 && fb[1] == 0 && fb[2] == 0 && fb[3] == 255);
  CHECK(fb[7 * 4] == 239);  // last pixel of the tile
  CHECK(fb[8 * 4] == 0 && fb[8 * 4 + 3] == 255);
  const std::size_t row1 = static_cast<std::size_t>(c.width()) * 4;
  CHECK(fb[row1] == 239);  // second line
  const std::size_t row8 = row1 * 8;
  CHECK(fb[row8] == 0);  // below the tile

  // Audio: about 801 stereo frames at 48 kHz for 60 Hz, with a tone playing.
  CHECK(c.audioFrameCount() >= 799 && c.audioFrameCount() <= 803);
  bool sound = false;
  for (std::size_t i = 0; i < c.audioFrameCount() * 2; ++i)
    sound = sound || c.audioSamples()[i] != 0.0f;
  CHECK(sound);
}

void testFm() {
  // FM tone alone: a full-scale channel peaks around 0.25.
  SegaMegaDrive c;
  CHECK(run(c, buildRom("U", false, false, true)));
  for (int i = 0; i < 3; ++i) c.stepFrame();
  const auto s = state(c);
  CHECK(s["ym"]["ch"][0]["fnum"].get<int>() == 1230);
  CHECK(s["ym"]["ch"][0]["alg"].get<int>() == 7);
  CHECK(s["ym"]["op"][0][3]["keyOn"].get<bool>());
  CHECK(s["ym"]["op"][0][3]["volume"].get<int>() == 0);
  float peak = 0;
  for (std::size_t i = 0; i < c.audioFrameCount() * 2; ++i)
    peak = std::max(peak, std::fabs(c.audioSamples()[i]));
  CHECK(peak > 0.2f && peak <= 0.26f);

  // Nothing programmed, no PSG: silence.
  SegaMegaDrive q;
  CHECK(run(q, buildRom("U", false, false, false)));
  for (int i = 0; i < 3; ++i) q.stepFrame();
  float quiet = 0;
  for (std::size_t i = 0; i < q.audioFrameCount() * 2; ++i)
    quiet = std::max(quiet, std::fabs(q.audioSamples()[i]));
  CHECK(quiet == 0.0f);

  // FM and PSG are mixed (the sum never exceeds full scale).
  SegaMegaDrive both;
  CHECK(run(both, buildRom("U", false, true, true)));
  for (int i = 0; i < 3; ++i) both.stepFrame();
  float mix = 0;
  for (std::size_t i = 0; i < both.audioFrameCount() * 2; ++i)
    mix = std::max(mix, std::fabs(both.audioSamples()[i]));
  CHECK(mix > peak && mix <= 1.0f);

  // The FM registers survive a state round trip.
  const std::string saved = c.saveState();
  c.stepFrame();
  const std::string expected = c.saveState();
  c.stepFrame();
  CHECK(c.loadState(saved));
  c.stepFrame();
  CHECK(c.saveState() == expected);
}

void testPad() {
  SegaMegaDrive c;
  CHECK(run(c, buildRom("U", false)));
  c.stepFrame();
  c.stepFrame();
  CHECK(ramLong(state(c), 4) >> 24 == 0x7F);  // nothing pressed
  c.setKey(SegaMegaDrive::kUp, true);
  c.setKey(SegaMegaDrive::kB, true);
  c.stepFrame();
  c.stepFrame();
  CHECK(ramLong(state(c), 4) >> 24 == 0x6E);
  c.setKey(SegaMegaDrive::kUp, false);
  c.setKey(SegaMegaDrive::kB, false);
  c.setKey(SegaMegaDrive::kRight, true);
  c.setKey(SegaMegaDrive::kC, true);
  c.stepFrame();
  c.stepFrame();
  CHECK(ramLong(state(c), 4) >> 24 == 0x57);  // C and Right pressed
  c.setKey(99, true);                         // unknown keys are ignored
  c.setKey(-1, true);
}

void testPalAndReset() {
  SegaMegaDrive c;
  CHECK(run(c, buildRom("E", false)));
  CHECK(c.isPAL());
  for (int i = 0; i < 3; ++i) c.stepFrame();
  CHECK(c.audioFrameCount() >= 962 && c.audioFrameCount() <= 968);
  CHECK(ramLong(state(c), 0) >= 2);

  c.reset();
  CHECK(ramLong(state(c), 0) == 0);  // work RAM cleared
  CHECK(c.isPAL());
  c.stepFrame();
  c.stepFrame();
  CHECK(ramLong(state(c), 0) >= 1);
  c.setAudioSampleRate(44100);
  c.stepFrame();
  CHECK(c.audioFrameCount() >= 880 && c.audioFrameCount() <= 888);
}

void testStateRoundTrip() {
  SegaMegaDrive c;
  CHECK(run(c, buildRom("U", false)));
  c.stepFrame();
  c.stepFrame();
  const std::string saved = c.saveState();
  c.stepFrame();
  const std::string expected = c.saveState();
  const std::vector<uint8_t> picture(c.framebuffer(),
                                     c.framebuffer() + 320 * 224 * 4);
  const std::size_t audio = c.audioFrameCount();

  c.stepFrame();
  c.stepFrame();  // drift away
  CHECK(c.loadState(saved));
  c.stepFrame();
  CHECK(c.saveState() == expected);  // fully deterministic
  CHECK(std::memcmp(picture.data(), c.framebuffer(), picture.size()) == 0);
  CHECK(c.audioFrameCount() == audio);

  CHECK(!c.loadState("{not json"));
  CHECK(!c.loadState("{}"));
  SegaMegaDrive empty;
  CHECK(!empty.loadState(saved));  // nothing loaded yet
}

void testBattery() {
  SegaMegaDrive c;
  CHECK(!c.hasBattery());
  CHECK(run(c, buildRom("U", true)));
  CHECK(c.hasBattery());
  c.stepFrame();
  CHECK(c.consumeRamDirty());
  CHECK(!c.consumeRamDirty());
  const auto ram = c.saveRam();
  CHECK(ram.size() == 0x80);
  CHECK(ram[0] == 0x5A);

  SegaMegaDrive d;
  CHECK(run(d, buildRom("U", true)));
  CHECK(d.loadRam(ram.data(), ram.size()));
  CHECK(!d.loadRam(ram.data(), ram.size() - 1));
  SegaMegaDrive none;
  CHECK(run(none, buildRom("U", false)));
  CHECK(!none.hasBattery());
  CHECK(!none.loadRam(ram.data(), ram.size()));
}

void testBadRom() {
  SegaMegaDrive c;
  const std::vector<uint8_t> tiny(0x40, 0);
  CHECK(!c.loadProgram(tiny.data(), tiny.size()));
  CHECK(!c.error().empty());
  c.stepFrame();  // must not crash
  CHECK(c.audioFrameCount() == 0);
  c.reset();
  CHECK(!c.hasBattery());
}

void testRegion() {
  // The region comes from the header: Japan is NTSC, Europe is PAL.
  SegaMegaDrive j;
  CHECK(run(j, buildRom("J", false)));
  CHECK(!j.isPAL());
  CHECK(j.cartridge().region() == MegaDriveCartridge::Region::Japan);
  SegaMegaDrive e;
  CHECK(run(e, buildRom("E", false)));
  CHECK(e.cartridge().region() == MegaDriveCartridge::Region::Europe);
}

}  // namespace

int main() {
  testBoot();
  testFm();
  testPad();
  testPalAndReset();
  testStateRoundTrip();
  testBattery();
  testBadRom();
  testRegion();
  if (failures == 0) std::printf("megadrive_console: all checks passed\n");
  return failures == 0 ? 0 : 1;
}

// Mega Drive cartridge and bus checks: image formats, header, regions, battery
// RAM, SSF2 mapper, memory map, Z80 arbitration and banking, VDP/PSG ports,
// controllers (3 and 6 buttons) and state round trip.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "emulators/audio/sega_psg/SegaPSG.hh"
#include "emulators/bus/megadrive_bus/MegaDriveBus.hh"
#include "emulators/cartridge/megadrive_cartridge/MegaDriveCartridge.hh"
#include "emulators/ppu/megadrive_vdp/MegaDriveVDP.hh"

namespace {

int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                 \
    }                                                             \
  } while (0)

void put(std::vector<uint8_t> &rom, std::size_t off, const char *s) {
  std::memcpy(&rom[off], s, std::strlen(s));
}

void put32(std::vector<uint8_t> &rom, std::size_t off, uint32_t v) {
  for (int i = 0; i < 4; ++i)
    rom[off + static_cast<std::size_t>(i)] =
        static_cast<uint8_t>(v >> (24 - 8 * i));
}

// A ROM of `size` bytes whose content is a position-dependent pattern, with a
// Mega Drive header declaring `regions`.
std::vector<uint8_t> makeRom(std::size_t size, const char *regions = "JUE") {
  std::vector<uint8_t> rom(size);
  for (std::size_t i = 0; i < size; ++i)
    rom[i] = static_cast<uint8_t>((i * 7 + 3) & 0xFF);
  std::memset(&rom[0x100], ' ', 0x100);
  put(rom, 0x100, "SEGA MEGA DRIVE ");
  put(rom, 0x110, "(C)TEST 2026.DEC");
  put(rom, 0x120, "TEST ROM DOMESTIC");
  put(rom, 0x150, "TEST ROM OVERSEAS");
  put(rom, 0x180, "GM 00000001-00");
  put(rom, 0x1F0, regions);
  rom[0x1B0] = 0;
  rom[0x1B1] = 0;
  return rom;
}

void addSram(std::vector<uint8_t> &rom, uint32_t start, uint32_t end) {
  rom[0x1B0] = 'R';
  rom[0x1B1] = 'A';
  rom[0x1B2] = 0xF8;
  rom[0x1B3] = 0x20;
  put32(rom, 0x1B4, start);
  put32(rom, 0x1B8, end);
}

bool loadRom(MegaDriveCartridge &c, const std::vector<uint8_t> &rom) {
  return c.load(rom.data(), rom.size());
}

void testFormats() {
  MegaDriveCartridge c;
  CHECK(!c.load(nullptr, 0));
  CHECK(!c.error().empty());
  const std::vector<uint8_t> tiny(0x100, 0);
  CHECK(!c.load(tiny.data(), tiny.size()));

  const auto rom = makeRom(0x400);
  CHECK(loadRom(c, rom));
  CHECK(c.header().system == "SEGA MEGA DRIVE");
  CHECK(c.header().overseasName == "TEST ROM OVERSEAS");
  CHECK(c.header().domesticName == "TEST ROM DOMESTIC");
  CHECK(c.header().serial == "GM 00000001-00");
  CHECK(c.romSize() == 0x400);
  CHECK(c.readByte(0x10) == rom[0x10]);
  CHECK(c.readWord(0x10) ==
        static_cast<uint16_t>((rom[0x10] << 8) | rom[0x11]));
  CHECK(c.readByte(0x410) == rom[0x10]);  // mirrored
  CHECK(c.readByte(0x3FFFFF & ~0x3FFu) == rom[0]);

  // Non power-of-two sizes are padded with 0xFF.
  const auto odd = makeRom(0x600);
  CHECK(loadRom(c, odd));
  CHECK(c.readByte(0x5FF) == odd[0x5FF]);
  CHECK(c.readByte(0x600) == 0xFF);

  // 512-byte copier header in front of a plain dump.
  auto withHeader = std::vector<uint8_t>(0x200, 0);
  withHeader.insert(withHeader.end(), rom.begin(), rom.end());
  CHECK(loadRom(c, withHeader));
  CHECK(c.header().system == "SEGA MEGA DRIVE");
  CHECK(c.readByte(0x10) == rom[0x10]);

  // SMD: header 0xAA 0xBB, 16 KiB blocks with odd bytes first.
  const auto plain = makeRom(0x8000);
  std::vector<uint8_t> smd(0x200, 0);
  smd[8] = 0xAA;
  smd[9] = 0xBB;
  for (std::size_t b = 0; b < 2; ++b) {
    std::vector<uint8_t> block(0x4000);
    for (std::size_t i = 0; i < 0x2000; ++i) {
      block[i] = plain[b * 0x4000 + 2 * i + 1];
      block[0x2000 + i] = plain[b * 0x4000 + 2 * i];
    }
    smd.insert(smd.end(), block.begin(), block.end());
  }
  CHECK(loadRom(c, smd));
  bool same = true;
  for (uint32_t a = 0; a < 0x8000; ++a)
    same = same && c.readByte(a) == plain[a];
  CHECK(same);

  // Too large.
  const std::vector<uint8_t> huge(MegaDriveCartridge::kMaxSize + 2, 0);
  CHECK(!c.load(huge.data(), huge.size()));
}

void testRegionsAndChecksum() {
  MegaDriveCartridge c;
  auto region = [&c](const char *r) {
    loadRom(c, makeRom(0x400, r));
    return c.region();
  };
  using R = MegaDriveCartridge::Region;
  CHECK(region("J") == R::Japan);
  CHECK(region("U") == R::USA);
  CHECK(region("E") == R::Europe);
  CHECK(region("JUE") == R::USA);
  CHECK(region("JE") == R::Japan);
  CHECK(region("1  ") == R::Japan);
  CHECK(region("4  ") == R::USA);
  CHECK(region("8  ") == R::Europe);
  CHECK(region("C  ") == R::USA);
  CHECK(region("   ") == R::USA);
  loadRom(c, makeRom(0x400, "E"));
  CHECK(c.isPAL());
  loadRom(c, makeRom(0x400, "U"));
  CHECK(!c.isPAL());

  const auto rom = makeRom(0x400);
  loadRom(c, rom);
  uint32_t sum = 0;
  for (std::size_t a = 0x200; a < 0x400; a += 2)
    sum += static_cast<uint32_t>((rom[a] << 8) | rom[a + 1]);
  CHECK(c.computeChecksum() == static_cast<uint16_t>(sum));
}

void testBatteryRam() {
  MegaDriveCartridge c;
  auto rom = makeRom(0x10000);
  addSram(rom, 0x200001, 0x203FFF);  // odd lane, 8 KiB
  CHECK(loadRom(c, rom));
  CHECK(c.hasBattery());
  CHECK(c.batteryRam().size() == 0x2000);
  CHECK(c.readByte(0x200001) == 0xFF);  // blank
  c.writeByte(0x200001, 0x55);
  c.writeByte(0x200003, 0x66);
  c.writeByte(0x200002, 0x77);  // even lane: ignored
  CHECK(c.readByte(0x200001) == 0x55 && c.readByte(0x200003) == 0x66);
  CHECK(c.readByte(0x200002) == 0xFF);
  CHECK(c.batteryRam()[0] == 0x55 && c.batteryRam()[1] == 0x66);
  CHECK(c.consumeRamDirty());
  CHECK(!c.consumeRamDirty());
  c.writeByte(0x200001, 0x55);  // same value: not dirty
  CHECK(!c.consumeRamDirty());
  c.writeByte(0x204001, 0x11);  // outside the range
  CHECK(c.readByte(0x204001) == rom[0x4001 & 0xFFFF]);

  const std::vector<uint8_t> saved = c.batteryRam();
  loadRom(c, rom);
  CHECK(c.readByte(0x200001) == 0xFF);
  CHECK(c.loadBatteryRam(saved.data(), saved.size()));
  CHECK(c.readByte(0x200003) == 0x66);
  CHECK(!c.loadBatteryRam(saved.data(), saved.size() - 1));

  // 16-bit lane stores both bytes; even lane only even addresses.
  auto both = makeRom(0x10000);
  addSram(both, 0x200000, 0x2003FF);
  loadRom(c, both);
  CHECK(c.batteryRam().size() == 0x400);
  c.writeByte(0x200000, 1);
  c.writeByte(0x200001, 2);
  CHECK(c.readByte(0x200000) == 1 && c.readByte(0x200001) == 2);
  auto even = makeRom(0x10000);
  addSram(even, 0x200000, 0x2003FE);
  loadRom(c, even);
  CHECK(c.batteryRam().size() == 0x200);
  c.writeByte(0x200000, 9);
  c.writeByte(0x200001, 8);
  CHECK(c.readByte(0x200000) == 9 && c.readByte(0x200001) == 0xFF);

  // Without the "RA" marker there is no battery.
  loadRom(c, makeRom(0x10000));
  CHECK(!c.hasBattery());
  CHECK(!c.loadBatteryRam(saved.data(), saved.size()));

  // A ROM over 2 MiB maps the SRAM only through 0xA130F1 bit 0.
  auto big = makeRom(0x300000);
  addSram(big, 0x200001, 0x203FFF);
  loadRom(c, big);
  CHECK(c.readByte(0x200001) == big[0x200001]);  // ROM visible
  c.writeMapper(0xA130F1, 1);
  CHECK(c.readByte(0x200001) == 0xFF);  // SRAM visible
  c.writeByte(0x200001, 0x42);
  CHECK(c.readByte(0x200001) == 0x42);
  c.writeMapper(0xA130F1, 3);  // write-protected
  c.writeByte(0x200001, 0x43);
  CHECK(c.readByte(0x200001) == 0x42);
  c.writeMapper(0xA130F1, 0);
  CHECK(c.readByte(0x200001) == big[0x200001]);
  c.writeMapper(0xA130F1, 1);
  c.reset();  // reset hides it again but keeps the data
  CHECK(c.readByte(0x200001) == big[0x200001]);
  c.writeMapper(0xA130F1, 1);
  CHECK(c.readByte(0x200001) == 0x42);
}

void testSSF2() {
  MegaDriveCartridge c;
  std::vector<uint8_t> rom(0x500000);
  for (std::size_t i = 0; i < rom.size(); ++i) rom[i] = 0;
  std::memset(&rom[0x100], ' ', 0x100);
  put(rom, 0x100, "SEGA SSF        ");
  for (std::size_t page = 0; page < 10; ++page)
    rom[page * 0x80000 + 0x10] = static_cast<uint8_t>(0xA0 + page);
  CHECK(loadRom(c, rom));
  CHECK(c.readByte(0x080010) == 0xA1);  // default: page n in slot n
  CHECK(c.readByte(0x380010) == 0xA7);
  c.writeMapper(0xA130F3, 9);
  CHECK(c.readByte(0x080010) == 0xA9);
  CHECK(c.readByte(0x100010) == 0xA2);
  c.writeMapper(0xA130FF, 8);
  CHECK(c.readByte(0x380010) == 0xA8);
  CHECK(c.readByte(0x000010) == 0xA0);  // slot 0 is fixed
  c.writeMapper(0xA130F2, 5);           // even addresses are not registers
  CHECK(c.readByte(0x080010) == 0xA9);
  c.reset();
  CHECK(c.readByte(0x080010) == 0xA1);

  // No mapper below 4 MiB.
  MegaDriveCartridge d;
  loadRom(d, makeRom(0x100000));
  d.writeMapper(0xA130F3, 3);
  CHECK(d.readByte(0x080010) == makeRom(0x100000)[0x080010]);
}

struct Rig {
  MegaDriveCartridge cart;
  MegaDriveVDP vdp;
  SegaPSG psg;
  MegaDriveBus bus;
  std::vector<uint8_t> rom;
  explicit Rig(std::size_t size = 0x100000, const char *regions = "JUE")
      : bus(cart, vdp, psg), rom(makeRom(size, regions)) {
    cart.load(rom.data(), rom.size());
  }
};

void testMemoryMap() {
  Rig r;
  auto &b = r.bus;
  // Cartridge.
  CHECK(b.readByte(0x000020) == r.rom[0x20]);
  CHECK(b.readWord(0x000020) ==
        static_cast<uint16_t>((r.rom[0x20] << 8) | r.rom[0x21]));
  // Work RAM, mirrored every 64 KiB.
  b.writeWord(0xFF0010, 0x1234);
  CHECK(b.readWord(0xFF0010) == 0x1234);
  CHECK(b.readByte(0xFF0010) == 0x12 && b.readByte(0xFF0011) == 0x34);
  CHECK(b.readWord(0xE00010) == 0x1234);
  CHECK(b.readWord(0xFE0010) == 0x1234);
  b.writeByte(0xFF0011, 0x99);
  CHECK(b.readWord(0xFF0010) == 0x1299);
  b.writeByte(0xE12345, 0xAB);
  CHECK(b.readByte(0xE02345) == 0xAB);
  // ROM is read-only.
  b.writeWord(0x000020, 0xFFFF);
  CHECK(b.readByte(0x000020) == r.rom[0x20]);
  // Unmapped areas.
  CHECK(b.readByte(0x700000) == 0xFF);
  CHECK(b.readByte(0x900000) == 0xFF);
  // Reads through the DMA helper.
  CHECK(b.dmaRead(0x000100) ==
        static_cast<uint16_t>((r.rom[0x100] << 8) | r.rom[0x101]));
  b.writeWord(0xFF0100, 0xCAFE);
  CHECK(b.dmaRead(0xFF0100) == 0xCAFE);
}

void testVersionRegister() {
  {
    Rig r(0x400, "J");
    CHECK(r.bus.readByte(0xA10001) == 0x20);  // domestic, NTSC
  }
  {
    Rig r(0x400, "U");
    CHECK(r.bus.readByte(0xA10001) == 0xA0);  // overseas, NTSC
  }
  {
    Rig r(0x400, "E");
    CHECK(r.bus.readByte(0xA10001) == 0xE0);  // overseas, PAL
  }
}

void testZ80Arbitration() {
  Rig r;
  auto &b = r.bus;
  CHECK(b.consumeZ80ResetEdge());  // power-on
  CHECK(!b.consumeZ80ResetEdge());
  CHECK(!b.z80Running());  // held in reset

  // Without the bus the Z80 area is not reachable.
  CHECK(b.readByte(0xA00000) == 0xFF);
  b.writeByte(0xA00000, 0x11);
  CHECK(b.z80Bus().read(0x0000) == 0x00);

  CHECK(b.readWord(0xA11100) == 0x0100);  // bus not granted
  b.writeWord(0xA11100, 0x0100);
  CHECK(b.readWord(0xA11100) == 0x0000);  // granted
  CHECK((b.readByte(0xA11100) & 1) == 0);
  b.writeByte(0xA00000, 0x11);
  b.writeByte(0xA01FFF, 0x22);
  CHECK(b.z80Bus().read(0x0000) == 0x11);
  CHECK(b.z80Bus().read(0x1FFF) == 0x22);
  CHECK(b.z80Bus().read(0x2000) == 0x11);  // mirror
  CHECK(b.readByte(0xA00000) == 0x11);
  // Word accesses use the high byte and replicate it on reads.
  b.writeWord(0xA00010, 0x3344);
  CHECK(b.z80Bus().read(0x0010) == 0x33 && b.z80Bus().read(0x0011) == 0x00);
  CHECK(b.readWord(0xA00010) == 0x3333);

  // Reset line.
  CHECK(!b.z80Running());
  b.writeWord(0xA11200, 0x0100);  // release /RESET
  CHECK(!b.z80Running());         // still held by the bus request
  b.writeWord(0xA11100, 0x0000);  // give the bus back
  CHECK(b.z80Running());
  CHECK(!b.consumeZ80ResetEdge());
  b.writeWord(0xA11200, 0x0000);  // assert /RESET
  CHECK(!b.z80Running());
  CHECK(b.consumeZ80ResetEdge());
  b.writeByte(0xA11100, 0x01);  // byte writes on the high byte also work
  CHECK(b.readWord(0xA11100) == 0x0000);
}

void testZ80Banking() {
  Rig r(0x200000);
  auto &b = r.bus;
  Z80Bus &z = b.z80Bus();
  auto setBank = [&z](uint32_t bank) {
    for (int i = 0; i < 9; ++i)
      z.write(0x6000, static_cast<uint8_t>((bank >> i) & 1));
  };
  setBank(0x10);  // 68000 address 0x080000
  CHECK(z.read(0x8000) == r.rom[0x080000]);
  CHECK(z.read(0xFFFF) == r.rom[0x087FFF]);
  setBank(0x1C0);  // 0xE00000: work RAM
  b.writeByte(0xFF0000, 0x5A);
  CHECK(z.read(0x8000) == 0x5A);  // 0xE00000 area is the work RAM
  b.writeByte(0xE00123, 0x77);
  CHECK(z.read(0x8123) == 0x77);
  z.write(0x8124, 0x88);
  CHECK(b.readByte(0xE00124) == 0x88);
  // The Z80 cannot reach its own memory through the window.
  setBank(0x140);  // 0xA00000
  CHECK(z.read(0x8000) == 0xFF);
  // ROM through the window while bank bits are shifted in LSB first.
  setBank(0x01);  // 0x008000
  CHECK(z.read(0x8000) == r.rom[0x8000]);
  // Z80 I/O ports are not connected.
  CHECK(z.readPort(0) == 0xFF);
  z.writePort(0, 1);
}

class FakeFM : public MegaDriveFM {
 public:
  void write(int port, uint8_t value) override {
    lastPort = port;
    lastValue = value;
  }
  uint8_t read(int port) override { return static_cast<uint8_t>(0x80 + port); }
  int lastPort = -1;
  uint8_t lastValue = 0;
};

void testVdpPsgFm() {
  Rig r;
  auto &b = r.bus;
  // VDP control/data ports (word accesses).
  b.writeWord(0xC00004, 0x8144);
  CHECK(r.vdp.reg(1) == 0x44);
  b.writeWord(0xC00004, 0x8F02);
  b.writeWord(0xC00004, 0x4000);  // VRAM write at 0
  b.writeWord(0xC00004, 0x0000);
  b.writeWord(0xC00000, 0x1234);
  CHECK(r.vdp.vram()[0] == 0x12 && r.vdp.vram()[1] == 0x34);
  b.writeWord(0xC00006, 0x8155);  // control port mirror
  CHECK(r.vdp.reg(1) == 0x55);
  // Byte writes to the data port are replicated on both halves.
  b.writeWord(0xC00004, 0x4000);
  b.writeWord(0xC00004, 0x0000);
  b.writeByte(0xC00001, 0xAB);
  CHECK(r.vdp.vram()[0] == 0xAB && r.vdp.vram()[1] == 0xAB);
  // Status and mirrors.
  CHECK((b.readWord(0xC00004) & 0x3600) == 0x3600);
  CHECK((b.readWord(0xC00104) & 0x3600) == 0x3600);
  CHECK(b.readWord(0xC00008) == r.vdp.readHV());
  // Read back VRAM through the data port.
  b.writeWord(0xC00004, 0x0000);
  b.writeWord(0xC00004, 0x0000);
  CHECK(b.readWord(0xC00000) == 0xABAB);

  // PSG: volume of channel 0 through the odd byte at 0xC00011.
  b.writeByte(0xC00011, 0x9A);
  CHECK(r.psg.getState().volume[0] == 0x0A);
  // ... and from the Z80 side at 0x7F11.
  r.bus.z80Bus().write(0x7F11, 0x93);
  CHECK(r.psg.getState().volume[0] == 0x03);

  // YM2612 on both sides.
  FakeFM fm;
  b.setFM(&fm);
  b.writeWord(0xA11100, 0x0100);
  b.writeByte(0xA04001, 0x2B);
  CHECK(fm.lastPort == 1 && fm.lastValue == 0x2B);
  b.writeByte(0xA04002, 0x07);
  CHECK(fm.lastPort == 2 && fm.lastValue == 0x07);
  CHECK(b.readByte(0xA04000) == 0x80);
  r.bus.z80Bus().write(0x4003, 0x55);
  CHECK(fm.lastPort == 3 && fm.lastValue == 0x55);
  CHECK(r.bus.z80Bus().read(0x4001) == 0x81);
  b.setFM(nullptr);
  CHECK(b.readByte(0xA04000) == 0x00);
}

void testPads() {
  Rig r;
  auto &b = r.bus;
  b.writeByte(0xA10009, 0x40);  // TH is an output
  b.setPad(0, MegaDriveBus::kUp | MegaDriveBus::kB);
  b.writeByte(0xA10003, 0x40);  // TH = 1
  CHECK(b.readByte(0xA10003) == 0x6E);
  b.writeByte(0xA10003, 0x00);  // TH = 0
  CHECK(b.readByte(0xA10003) == 0x32);
  b.setPad(0, MegaDriveBus::kStart | MegaDriveBus::kA | MegaDriveBus::kC);
  CHECK(b.readByte(0xA10003) == 0x03);  // TH low: left/right read as 0
  b.writeByte(0xA10003, 0x40);
  CHECK(b.readByte(0xA10003) == 0x5F);
  b.setPad(0, 0);
  CHECK(b.readByte(0xA10003) == 0x7F);

  // Control register reads back; with TH as an input it floats high.
  CHECK(b.readByte(0xA10009) == 0x40);
  b.writeByte(0xA10009, 0x00);
  CHECK((b.readByte(0xA10003) & 0x40) != 0);
  // Second pad is independent.
  b.setPad(1, MegaDriveBus::kLeft);
  b.writeByte(0xA1000B, 0x40);
  b.writeByte(0xA10005, 0x40);
  CHECK(b.readByte(0xA10005) == 0x7B);

  // Six-button pad: X, Y, Z, Mode on the fourth TH cycle.
  b.writeByte(0xA10009, 0x40);
  b.tick(13000);  // forget the TH edges counted so far
  b.setSixButton(0, true);
  b.setPad(0, MegaDriveBus::kX | MegaDriveBus::kMode);
  auto th = [&b](uint8_t v) { b.writeByte(0xA10003, v); };
  th(0x40);
  CHECK(b.readByte(0xA10003) == 0x7F);
  th(0x00);
  th(0x40);  // cycle 1
  th(0x00);
  th(0x40);  // cycle 2
  th(0x00);
  CHECK((b.readByte(0xA10003) & 0x0F) == 0x00);  // six-button identifier
  th(0x40);                                      // cycle 3: extra buttons
  CHECK((b.readByte(0xA10003) & 0x0F) == 0x03);  // Z=1, Y=1, X=0, Mode=0
  th(0x00);
  CHECK((b.readByte(0xA10003) & 0x0F) == 0x0F);
  th(0x40);  // wraps to the normal sequence
  CHECK((b.readByte(0xA10003) & 0x0F) == 0x0F);
  // The sequence also restarts after a timeout.
  th(0x00);
  th(0x40);
  th(0x00);
  th(0x40);
  th(0x00);
  th(0x40);  // phase 3
  b.tick(13000);
  CHECK((b.readByte(0xA10003) & 0x0F) == 0x0F);
  // A three-button pad never shows the extra bits.
  b.setSixButton(0, false);
  b.setPad(0, MegaDriveBus::kX);
  th(0x00);
  th(0x40);
  th(0x00);
  th(0x40);
  th(0x00);
  th(0x40);
  CHECK((b.readByte(0xA10003) & 0x0F) == 0x0F);
}

void testState() {
  Rig r;
  auto &b = r.bus;
  b.writeWord(0xFF0000, 0xBEEF);
  b.writeWord(0xA11100, 0x0100);
  b.writeByte(0xA00004, 0x66);
  b.z80Bus().write(0x6000, 1);
  const MegaDriveBusState s = b.getState();
  const nlohmann::json j = s;
  const MegaDriveBusState back = j.get<MegaDriveBusState>();
  CHECK(back.ram == s.ram && back.zram == s.zram);
  CHECK(back.busRequested && back.z80Bank == s.z80Bank);
  b.reset();
  CHECK(b.readWord(0xFF0000) == 0x0000);
  b.setState(back);
  CHECK(b.readWord(0xFF0000) == 0xBEEF);

  const MegaDriveCartridgeState cs = r.cart.getState();
  const nlohmann::json cj = cs;
  r.cart.setState(cj.get<MegaDriveCartridgeState>());
}

}  // namespace

int main() {
  testFormats();
  testRegionsAndChecksum();
  testBatteryRam();
  testSSF2();
  testMemoryMap();
  testVersionRegister();
  testZ80Arbitration();
  testZ80Banking();
  testVdpPsgFm();
  testPads();
  testState();
  if (failures == 0) std::printf("megadrive_bus: all checks passed\n");
  return failures == 0 ? 0 : 1;
}

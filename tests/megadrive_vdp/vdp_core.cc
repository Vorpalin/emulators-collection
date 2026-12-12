// Mega Drive VDP checks: port protocol, memories, planes, window, sprites,
// priorities, shadow/highlight, DMA, interrupts, status and timing. Everything
// is driven through the CPU-visible ports.

#include <cstdint>
#include <cstdio>
#include <vector>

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

// RGB555 of a 3-bit-per-channel CRAM colour at an intensity level
// (0 shadow, 1 normal, 2 highlight).
uint16_t rgb(unsigned r, unsigned g, unsigned b, int intensity = 1) {
  auto ch = [intensity](unsigned v) {
    const unsigned level =
        intensity == 0 ? v : (intensity == 1 ? v * 2 : v + 7);
    return (level * 31 + 7) / 15;
  };
  return static_cast<uint16_t>((ch(b) << 10) | (ch(g) << 5) | ch(r));
}

constexpr uint16_t kRed = 0x00E, kGreen = 0x0E0, kBlue = 0xE00;

void setReg(MegaDriveVDP &v, int r, uint8_t value) {
  v.writeControl(static_cast<uint16_t>(0x8000 | (r << 8) | value));
}

void setAddr(MegaDriveVDP &v, uint32_t addr, int code) {
  v.writeControl(static_cast<uint16_t>(((code & 3) << 14) | (addr & 0x3FFF)));
  v.writeControl(
      static_cast<uint16_t>(((code >> 2) << 4) | ((addr >> 14) & 3)));
}

void writeVRAM(MegaDriveVDP &v, uint32_t addr, const std::vector<uint16_t> &w) {
  setReg(v, 15, 2);
  setAddr(v, addr, 1);
  for (uint16_t x : w) v.writeData(x);
}

void writeCRAM(MegaDriveVDP &v, int index, uint16_t color) {
  setReg(v, 15, 2);
  setAddr(v, static_cast<uint32_t>(index) * 2, 3);
  v.writeData(color);
}

void solidTile(MegaDriveVDP &v, int tile, unsigned color) {
  const uint16_t px = static_cast<uint16_t>(color * 0x1111);
  writeVRAM(v, static_cast<uint32_t>(tile) * 32, std::vector<uint16_t>(16, px));
}

void runLines(MegaDriveVDP &v, int lines) {
  for (int i = 0; i < lines; ++i) {
    const int start = v.currentLine();
    while (v.currentLine() == start) v.tick(10);
  }
}

void runToLine(MegaDriveVDP &v, int line) {
  while (v.currentLine() != line) v.tick(10);
}

// Planes A at 0xC000, B at 0xE000, sprites at 0xD800, hscroll at 0xDC00,
// window at 0xB000; 32x32 planes; display on, H40.
void basicMode(MegaDriveVDP &v) {
  setReg(v, 1, 0x44);
  setReg(v, 2, 0x30);
  setReg(v, 3, 0x2C);
  setReg(v, 4, 0x07);
  setReg(v, 5, 0x6C);
  setReg(v, 12, 0x81);
  setReg(v, 13, 0x37);
  setReg(v, 16, 0x00);
  writeCRAM(v, 0, 0);
  writeCRAM(v, 1, kRed);
  writeCRAM(v, 2, kGreen);
  writeCRAM(v, 3, kBlue);
  writeCRAM(v, 17, kBlue);  // palette 1 colour 1
  solidTile(v, 1, 1);
  solidTile(v, 2, 2);
  solidTile(v, 3, 3);
}

void nameA(MegaDriveVDP &v, int cx, int cy, uint16_t e) {
  writeVRAM(v, 0xC000 + static_cast<uint32_t>(cy * 32 + cx) * 2, {e});
}
void nameB(MegaDriveVDP &v, int cx, int cy, uint16_t e) {
  writeVRAM(v, 0xE000 + static_cast<uint32_t>(cy * 32 + cx) * 2, {e});
}

uint16_t pixel(MegaDriveVDP &v, int x, int y) {
  return v.framebuffer()[static_cast<std::size_t>(y) * MegaDriveVDP::kMaxWidth +
                         static_cast<std::size_t>(x)];
}

void frame(MegaDriveVDP &v) {
  runToLine(v, 100);  // let line 0..99 render with the current registers
  runToLine(v, 0);
  runToLine(v, 100);
}

void testPorts() {
  MegaDriveVDP v;
  setReg(v, 1, 0x44);
  CHECK(v.reg(1) == 0x44);

  writeVRAM(v, 0x100, {0x1234, 0x5678});
  CHECK(v.vram()[0x100] == 0x12 && v.vram()[0x101] == 0x34);
  CHECK(v.vram()[0x102] == 0x56 && v.vram()[0x103] == 0x78);
  setAddr(v, 0x100, 0);
  CHECK(v.readData() == 0x1234);
  CHECK(v.readData() == 0x5678);

  // Odd addresses swap the bytes of the word.
  setAddr(v, 0x201, 1);
  v.writeData(0xAABB);
  CHECK(v.vram()[0x200] == 0xBB && v.vram()[0x201] == 0xAA);

  // Auto-increment register.
  setReg(v, 15, 4);
  setAddr(v, 0x400, 1);
  v.writeData(0x1111);
  v.writeData(0x2222);
  CHECK(v.vram()[0x400] == 0x11 && v.vram()[0x404] == 0x22);

  // Address bits 14-15 live in the second command word.
  setReg(v, 15, 2);
  setAddr(v, 0xC010, 1);
  v.writeData(0x7777);
  CHECK(v.vram()[0xC010] == 0x77);

  // CRAM keeps 9 bits; VSRAM 11 bits (entries >= 40 are ignored).
  setAddr(v, 0x04, 3);
  v.writeData(0xFFFF);
  CHECK(v.cram()[2] == 0x0EEE);
  setAddr(v, 0x04, 8);
  CHECK(v.readData() == 0x0EEE);
  setAddr(v, 0, 5);
  v.writeData(0xFFFF);
  CHECK(v.vsram()[0] == 0x07FF);
  setAddr(v, 80, 5);
  v.writeData(0x1234);  // out of range: must not crash
  setAddr(v, 0, 4);
  CHECK(v.readData() == 0x07FF);

  // A status read cancels a half-written command.
  v.writeControl(0x4010);
  (void)v.readControl();
  v.writeControl(0x8140);
  CHECK(v.reg(1) == 0x40);
}

void testStatusAndInterrupts() {
  MegaDriveVDP v;
  CHECK((v.readControl() & 1) == 0);
  v.setPAL(true);
  CHECK((v.readControl() & 1) == 1);
  v.setPAL(false);

  setReg(v, 1, 0x04);  // display off: always in vertical blank
  CHECK((v.readControl() & 0x08) != 0);
  setReg(v, 1, 0x44);
  CHECK((v.readControl() & 0x08) == 0);

  int frames = 0;
  v.onFrameReady([&frames] { ++frames; });
  runToLine(v, 223);
  CHECK((v.readControl() & 0x88) == 0);
  CHECK(!v.z80Irq());
  runToLine(v, 224);
  CHECK((v.readControl() & 0x88) == 0x88);
  CHECK(v.z80Irq());
  CHECK(frames == 1);
  CHECK(v.irqLevel() == 0);  // frame interrupt not enabled yet
  setReg(v, 1, 0x64);
  CHECK(v.irqLevel() == 6);
  v.acknowledgeInterrupt(6);
  CHECK(v.irqLevel() == 0);
  CHECK((v.readControl() & 0x80) != 0);  // flag stays until the next frame
  runToLine(v, 0);
  CHECK((v.readControl() & 0x80) == 0);
  CHECK(!v.z80Irq());

  // Line interrupt every 10 lines.
  setReg(v, 0, 0x14);
  setReg(v, 10, 9);
  runLines(v, 262);  // realign the line counter on a frame start
  v.acknowledgeInterrupt(4);
  v.acknowledgeInterrupt(6);
  runToLine(v, 8);
  CHECK(v.irqLevel() == 0);
  runToLine(v, 9);
  CHECK(v.irqLevel() == 4);
  v.acknowledgeInterrupt(4);
  runToLine(v, 18);
  CHECK(v.irqLevel() == 0);
  runToLine(v, 19);
  CHECK(v.irqLevel() == 4);

  // Frame length: 262 lines (NTSC) or 313 (PAL).
  MegaDriveVDP n;
  runLines(n, 261);
  CHECK(n.currentLine() == 261);
  runLines(n, 1);
  CHECK(n.currentLine() == 0);
  MegaDriveVDP p;
  p.setPAL(true);
  runLines(p, 312);
  CHECK(p.currentLine() == 312);
  runLines(p, 1);
  CHECK(p.currentLine() == 0);

  // V counter: continuous up to 0xEA, then jumps back to 0xE5 (NTSC V28).
  MegaDriveVDP c;
  runToLine(c, 100);
  CHECK((c.readHV() >> 8) == 100);
  runToLine(c, 235);
  CHECK((c.readHV() >> 8) == 0xE5);
  runToLine(c, 261);
  CHECK((c.readHV() >> 8) == 0xFF);
}

void testPlanes() {
  MegaDriveVDP v;
  basicMode(v);
  setReg(v, 7, 0x03);  // backdrop: palette 0 colour 3 (blue)
  nameA(v, 0, 0, 1);
  nameB(v, 0, 0, 2);
  nameB(v, 1, 0, 2);
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(7, 0, 0));  // A over B
  CHECK(pixel(v, 7, 7) == rgb(7, 0, 0));
  CHECK(pixel(v, 8, 0) == rgb(0, 7, 0));   // B where A is empty
  CHECK(pixel(v, 16, 0) == rgb(0, 0, 7));  // backdrop

  nameB(v, 0, 0, 0x8002);  // B with priority beats A without
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(0, 7, 0));

  nameB(v, 0, 0, 2);
  nameA(v, 0, 0, 0x2001);  // palette 1
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(0, 0, 7));

  // Flips: tile 4 has a single opaque pixel at its top left.
  writeVRAM(v, 4 * 32, {0x1000, 0x0000});
  nameA(v, 0, 0, 0);
  nameA(v, 2, 0, 4);
  nameA(v, 3, 0, 0x0804);  // horizontal flip
  nameA(v, 4, 0, 0x1004);  // vertical flip
  frame(v);
  CHECK(pixel(v, 16, 0) == rgb(7, 0, 0));
  CHECK(pixel(v, 17, 0) != rgb(7, 0, 0));
  CHECK(pixel(v, 31, 0) == rgb(7, 0, 0));  // flipped: top right
  CHECK(pixel(v, 32, 7) == rgb(7, 0, 0));  // v-flipped: bottom left
  CHECK(pixel(v, 32, 0) != rgb(7, 0, 0));
}

void testScroll() {
  MegaDriveVDP v;
  basicMode(v);
  setReg(v, 7, 0x00);
  nameA(v, 0, 0, 1);
  nameA(v, 0, 1, 2);
  writeVRAM(v, 0xDC00, {8, 0});  // plane A shifted right by 8
  frame(v);
  CHECK(pixel(v, 8, 0) == rgb(7, 0, 0));
  CHECK(pixel(v, 0, 0) == rgb(0, 0, 0));

  // Per-line horizontal scroll.
  setReg(v, 11, 0x03);
  writeVRAM(v, 0xDC00 + 4 * 1, {16, 0});  // line 1 only
  frame(v);
  CHECK(pixel(v, 8, 0) == rgb(7, 0, 0));   // line 0 keeps its scroll of 8
  CHECK(pixel(v, 16, 1) == rgb(7, 0, 0));  // line 1 scrolls by 16
  CHECK(pixel(v, 8, 1) == rgb(0, 0, 0));
  nameA(v, 0, 0, 1);
  setReg(v, 11, 0x00);
  writeVRAM(v, 0xDC00, {0, 0});

  // Vertical scroll: plane A moved up by 8 lines shows cell row 1.
  setAddr(v, 0, 5);
  v.writeData(8);
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(0, 7, 0));

  // Per-column vertical scroll: column 1 (x 16-31) uses entry 2.
  setReg(v, 11, 0x04);
  setAddr(v, 4, 5);
  v.writeData(0);
  nameA(v, 2, 0, 1);
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(0, 7, 0));   // column 0: scrolled
  CHECK(pixel(v, 16, 0) == rgb(7, 0, 0));  // column 1: not scrolled
}

void testWindow() {
  MegaDriveVDP v;
  basicMode(v);
  setReg(v, 7, 0x00);
  nameA(v, 0, 0, 1);
  nameA(v, 5, 0, 1);
  setReg(v, 17, 0x02);  // window covers the left 32 pixels
  writeVRAM(v, 0xB000, {3, 3, 3, 3});
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(0, 0, 7));  // window replaces plane A
  CHECK(pixel(v, 31, 0) == rgb(0, 0, 7));
  CHECK(pixel(v, 40, 0) == rgb(7, 0, 0));  // plane A beyond the window
  setReg(v, 17, 0x82);                     // window on the right of x = 32
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(7, 0, 0));
  CHECK(pixel(v, 40, 0) != rgb(7, 0, 0));
  setReg(v, 17, 0x00);
  setReg(v, 18, 0x01);  // window covers the first 8 lines
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(0, 0, 7));
  CHECK(pixel(v, 0, 8) != rgb(0, 0, 7));
}

// Writes sprite `n`: position, size nibble (width<<2|height), link, attribute.
void sprite(MegaDriveVDP &v, int n, int x, int y, unsigned size, unsigned link,
            uint16_t attr) {
  writeVRAM(v, 0xD800 + static_cast<uint32_t>(n) * 8,
            {static_cast<uint16_t>(y + 128),
             static_cast<uint16_t>((size << 8) | link), attr,
             static_cast<uint16_t>(x + 128)});
}

void testSprites() {
  MegaDriveVDP v;
  basicMode(v);
  setReg(v, 7, 0x00);
  sprite(v, 0, 20, 10, 0, 0, 1);
  frame(v);
  CHECK(pixel(v, 20, 10) == rgb(7, 0, 0));
  CHECK(pixel(v, 27, 17) == rgb(7, 0, 0));
  CHECK(pixel(v, 28, 10) == rgb(0, 0, 0));
  CHECK(pixel(v, 20, 9) == rgb(0, 0, 0));
  CHECK(pixel(v, 20, 18) == rgb(0, 0, 0));

  // 2x2 cells: tiles are laid out column by column.
  solidTile(v, 5, 1);
  solidTile(v, 6, 2);
  solidTile(v, 7, 3);
  solidTile(v, 8, 1);
  sprite(v, 0, 40, 40, 0x5, 0, 5);
  frame(v);
  CHECK(pixel(v, 40, 40) == rgb(7, 0, 0));  // tile 5
  CHECK(pixel(v, 40, 48) == rgb(0, 7, 0));  // tile 6 (below)
  CHECK(pixel(v, 48, 40) == rgb(0, 0, 7));  // tile 7 (right)
  sprite(v, 0, 40, 40, 0x5, 0, 0x1805);     // both flips
  frame(v);
  CHECK(pixel(v, 40, 40) == rgb(7, 0, 0));  // tile 8 now at top left
  CHECK(pixel(v, 55, 55) == rgb(7, 0, 0));
  CHECK(pixel(v, 40, 55) == rgb(0, 0, 7));  // tile 7 moved to bottom left

  // Link list: sprite 0 -> sprite 3 (sprite 1 and 2 are not visited).
  sprite(v, 0, 100, 60, 0, 3, 1);
  sprite(v, 1, 120, 60, 0, 0, 1);
  sprite(v, 3, 140, 60, 0, 0, 2);
  frame(v);
  CHECK(pixel(v, 100, 60) == rgb(7, 0, 0));
  CHECK(pixel(v, 120, 60) == rgb(0, 0, 0));
  CHECK(pixel(v, 140, 60) == rgb(0, 7, 0));
}

void testPriorityAndFlags() {
  MegaDriveVDP v;
  basicMode(v);
  setReg(v, 7, 0x00);
  nameA(v, 0, 0, 3);            // plane A: blue, low priority
  sprite(v, 0, 0, 0, 0, 0, 1);  // sprite: red, low priority
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(7, 0, 0));  // sprite over A (both low)
  nameA(v, 0, 0, 0x8003);                 // A high
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(0, 0, 7));  // A high over sprite low
  sprite(v, 0, 0, 0, 0, 0, 0x8001);       // sprite high
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(7, 0, 0));
  nameA(v, 0, 0, 0);

  // Collision: two overlapping opaque sprites.
  sprite(v, 0, 60, 60, 0, 1, 1);
  sprite(v, 1, 64, 60, 0, 0, 2);
  (void)v.readControl();
  frame(v);
  CHECK((v.readControl() & 0x20) != 0);
  CHECK((v.readControl() & 0x20) == 0);     // cleared by the read
  CHECK(pixel(v, 64, 60) == rgb(7, 0, 0));  // first sprite wins

  // Overflow: 21 sprites on one line (H40 allows 20).
  for (int i = 0; i < 21; ++i)
    sprite(v, i, 4 + 12 * (i % 25), 80, 0,
           i == 20 ? 0U : static_cast<unsigned>(i + 1), 1);
  (void)v.readControl();
  frame(v);
  CHECK((v.readControl() & 0x40) != 0);
  CHECK(pixel(v, 4 + 12 * 19, 80) == rgb(7, 0, 0));  // 20th drawn
  CHECK(pixel(v, 4 + 12 * 20, 80) == rgb(0, 0, 0));  // 21st dropped

  // A sprite at x = 0 (raw) masks the sprites that follow it in the list.
  for (int i = 0; i < 21; ++i) sprite(v, i, 0, 0, 0, 0, 0);
  sprite(v, 0, 10, 120, 0, 1, 1);
  writeVRAM(v, 0xD800 + 8, {248, 2, 1, 0});  // y = 120, link 2, x raw 0
  sprite(v, 2, 30, 120, 0, 0, 1);
  frame(v);
  CHECK(pixel(v, 10, 120) == rgb(7, 0, 0));
  CHECK(pixel(v, 30, 120) == rgb(0, 0, 0));
}

void testShadowHighlight() {
  MegaDriveVDP v;
  basicMode(v);
  setReg(v, 7, 0x00);
  setReg(v, 12, 0x89);     // shadow / highlight on, H40
  writeCRAM(v, 1, 0x008);  // dim red: r3 = 4
  nameA(v, 0, 0, 1);       // low priority -> shadow
  nameA(v, 1, 0, 0x8001);  // high priority -> normal
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(4, 0, 0, 0));
  CHECK(pixel(v, 8, 0) == rgb(4, 0, 0, 1));
  CHECK(pixel(v, 100, 100) == rgb(0, 0, 0, 0));  // backdrop is shadowed

  // Sprite colour 14 of palette 3 highlights, 15 shadows what is below.
  writeVRAM(v, 9 * 32, std::vector<uint16_t>(16, 0xEEEE));
  writeVRAM(v, 10 * 32, std::vector<uint16_t>(16, 0xFFFF));
  sprite(v, 0, 0, 0, 0, 1, 0x6009);  // palette 3, tile 9, over shadowed A
  sprite(v, 1, 8, 0, 0, 0, 0x600A);  // over high-priority A
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(4, 0, 0, 1));  // shadow + highlight op = normal
  CHECK(pixel(v, 8, 0) == rgb(4, 0, 0, 0));  // shadow operator
  setReg(v, 12, 0x81);  // off: both are plain CRAM colours (black here)
  frame(v);
  CHECK(pixel(v, 0, 0) == rgb(0, 0, 0, 1));
  CHECK(pixel(v, 8, 0) == rgb(4, 0, 0, 1));  // high-priority A over the sprite
}

void testModes() {
  MegaDriveVDP v;
  CHECK(v.width() == 256);
  setReg(v, 12, 0x81);
  CHECK(v.width() == 320);
  CHECK(v.height() == 224);
  setReg(v, 1, 0x4C);
  CHECK(v.height() == 240);

  // Display off shows the backdrop.
  MegaDriveVDP d;
  basicMode(d);
  setReg(d, 7, 0x02);
  nameA(d, 0, 0, 1);
  setReg(d, 1, 0x04);
  frame(d);
  CHECK(pixel(d, 0, 0) == rgb(0, 7, 0));
}

void testDMA() {
  MegaDriveVDP v;
  std::vector<uint32_t> reads;
  v.setDMAReader([&reads](uint32_t a) {
    reads.push_back(a);
    return static_cast<uint16_t>(0xA000 + (a >> 1));
  });
  setReg(v, 1, 0x14);  // DMA enabled, display off (vertical blank)
  setReg(v, 15, 2);
  setReg(v, 19, 4);
  setReg(v, 20, 0);
  setReg(v, 21, 0x00);
  setReg(v, 22, 0x00);
  setReg(v, 23, 0x08);  // source 0x100000
  setAddr(v, 0x1000, 0x21);
  CHECK(reads.size() == 4 && reads[0] == 0x100000 && reads[3] == 0x100006);
  CHECK(v.vram()[0x1000] == 0xA0 && v.vram()[0x1001] == 0x00);
  CHECK(v.vram()[0x1006] == 0xA0 && v.vram()[0x1007] == 0x03);
  CHECK(v.reg(19) == 0 && v.reg(20) == 0);
  CHECK(v.takeDmaStall() == 4 * 17 / 7);
  CHECK(v.takeDmaStall() == 0);
  CHECK((v.readControl() & 0x02) != 0);  // DMA busy
  runLines(v, 1);
  CHECK((v.readControl() & 0x02) == 0);

  // DMA disabled in register 1: the command is ignored.
  setReg(v, 1, 0x04);
  reads.clear();
  setReg(v, 19, 2);
  setAddr(v, 0x2000, 0x21);
  CHECK(reads.empty());

  // Fill: the first data word is written, then the high byte is repeated.
  setReg(v, 1, 0x14);
  setReg(v, 15, 1);
  setReg(v, 19, 8);
  setReg(v, 20, 0);
  setReg(v, 23, 0x80);
  setAddr(v, 0x2000, 0x21);
  v.writeData(0x1234);
  CHECK(v.vram()[0x2000] == 0x12 && v.vram()[0x2001] == 0x34);
  for (uint32_t a = 0x2002; a <= 0x2007; ++a) CHECK(v.vram()[a] == 0x12);
  CHECK(v.vram()[0x2010] == 0);
  CHECK(v.reg(19) == 0);

  // Copy inside VRAM.
  v.setState(MegaDriveVDPState{});
  setReg(v, 1, 0x14);
  setReg(v, 15, 1);
  writeVRAM(v, 0x1000, {0x0102, 0x0304});
  setReg(v, 15, 1);
  setReg(v, 19, 4);
  setReg(v, 20, 0);
  setReg(v, 21, 0x00);
  setReg(v, 22, 0x10);
  setReg(v, 23, 0xC0);
  setAddr(v, 0x3000, 0x21);
  CHECK(v.vram()[0x3000] == 1 && v.vram()[0x3001] == 2);
  CHECK(v.vram()[0x3002] == 3 && v.vram()[0x3003] == 4);
}

void testState() {
  MegaDriveVDP v;
  basicMode(v);
  nameA(v, 0, 0, 1);
  runToLine(v, 50);
  const MegaDriveVDPState s = v.getState();
  const nlohmann::json j = s;
  const MegaDriveVDPState r = j.get<MegaDriveVDPState>();
  CHECK(r.line == 50 && r.vram == s.vram && r.cram == s.cram);
  MegaDriveVDP w;
  w.setState(r);
  CHECK(w.currentLine() == 50);
  CHECK(w.reg(1) == 0x44);
}

}  // namespace

int main() {
  testPorts();
  testStatusAndInterrupts();
  testPlanes();
  testScroll();
  testWindow();
  testSprites();
  testPriorityAndFlags();
  testShadowHighlight();
  testModes();
  testDMA();
  testState();
  if (failures == 0) std::printf("megadrive_vdp: all checks passed\n");
  return failures == 0 ? 0 : 1;
}

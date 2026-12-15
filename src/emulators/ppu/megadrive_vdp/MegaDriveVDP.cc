#include "emulators/ppu/megadrive_vdp/MegaDriveVDP.hh"

#include <algorithm>

namespace {

constexpr int kActiveClocks = 2560;  // Clocks of visible pixels in a line.

inline int planeCells(unsigned bits) {
  switch (bits & 3U) {
    case 1:
      return 64;
    case 3:
      return 128;
    default:
      return 32;
  }
}

}  // namespace

void MegaDriveVDP::reset() {
  const bool pal = s_.pal;
  s_ = MegaDriveVDPState{};
  s_.pal = pal;
  s_.reg[1] = 0x04;  // Mode 5 bit set, display and interrupts off.
  s_.reg[15] = 0x02;
  fb_.fill(0);
}

MegaDriveVDPState MegaDriveVDP::getState() const { return s_; }

// ---------------------------------------------------------------------------
// Ports
// ---------------------------------------------------------------------------

void MegaDriveVDP::advanceAddress() {
  s_.address = (s_.address + s_.reg[15]) & 0xFFFF;
}

void MegaDriveVDP::writeVramWord(uint32_t addr, uint16_t value) {
  const uint32_t a = addr & 0xFFFE;
  if ((addr & 1U) != 0)
    value = static_cast<uint16_t>((value << 8) | (value >> 8));
  s_.vram[a] = static_cast<uint8_t>(value >> 8);
  s_.vram[a + 1] = static_cast<uint8_t>(value);
}

void MegaDriveVDP::writeMemory(uint16_t value) {
  switch (s_.code & 0x0F) {
    case 1:
      writeVramWord(s_.address, value);
      break;
    case 3:
      s_.cram[(s_.address >> 1) & 0x3F] = value & 0x0EEE;
      break;
    case 5: {
      const uint32_t i = (s_.address >> 1) & 0x3F;
      if (i < 40) s_.vsram[i] = value & 0x07FF;
      break;
    }
    default:
      break;
  }
  advanceAddress();
}

uint16_t MegaDriveVDP::readData() {
  s_.commandPending = false;
  uint16_t v = 0;
  const uint32_t a = s_.address & 0xFFFE;
  switch (s_.code & 0x0F) {
    case 0:
      v = static_cast<uint16_t>((s_.vram[a] << 8) | s_.vram[a + 1]);
      break;
    case 8:
      v = s_.cram[(s_.address >> 1) & 0x3F];
      break;
    case 4: {
      const uint32_t i = (s_.address >> 1) & 0x3F;
      v = i < 40 ? s_.vsram[i] : 0;
      break;
    }
    default:
      break;
  }
  advanceAddress();
  s_.readBuffer = v;
  return v;
}

void MegaDriveVDP::writeData(uint16_t value) {
  s_.commandPending = false;
  if (s_.dmaFillPending) {
    s_.dmaFillPending = false;
    writeMemory(value);
    uint32_t length = s_.reg[19] | (static_cast<uint32_t>(s_.reg[20]) << 8);
    if (length == 0) length = 0x10000;
    dmaFill(value, length);
    return;
  }
  writeMemory(value);
}

uint16_t MegaDriveVDP::readControl() {
  s_.commandPending = false;
  const bool displayOn = (s_.reg[1] & 0x40) != 0;
  uint16_t st = 0x3600;  // FIFO empty.
  if (s_.vintFlag) st |= 0x80;
  if (s_.spriteOverflow) st |= 0x40;
  if (s_.spriteCollision) st |= 0x20;
  if (s_.line >= activeLines() || !displayOn) st |= 0x08;
  if (s_.lineClocks >= kActiveClocks) st |= 0x04;
  if (s_.dmaBusyClocks > 0) st |= 0x02;
  if (s_.pal) st |= 0x01;
  s_.spriteOverflow = false;
  s_.spriteCollision = false;
  return st;
}

void MegaDriveVDP::writeControl(uint16_t value) {
  if (s_.commandPending) {
    s_.commandPending = false;
    s_.code = static_cast<uint8_t>((s_.code & 0x03) | ((value >> 2) & 0x3C));
    s_.address =
        (s_.address & 0x3FFF) | (static_cast<uint32_t>(value & 3) << 14);
    if ((s_.code & 0x20) != 0) startDMA();
    return;
  }
  s_.code = static_cast<uint8_t>((s_.code & 0x3C) | (value >> 14));
  s_.address = (s_.address & 0xC000) | (value & 0x3FFF);
  if ((value & 0xC000) == 0x8000) {
    writeRegister((value >> 8) & 0x1F, static_cast<uint8_t>(value));
    return;
  }
  s_.commandPending = true;
}

void MegaDriveVDP::writeRegister(int index, uint8_t value) {
  if (index < 24) s_.reg[static_cast<std::size_t>(index)] = value;
}

uint16_t MegaDriveVDP::readHV() const {
  int v = s_.line;
  const bool v30 = (s_.reg[1] & 0x08) != 0;
  if (!s_.pal) {
    if (!v30 && v > 0xEA) v -= 6;
  } else {
    if (v > (v30 ? 0x10A : 0x102)) v -= 57;
  }
  const int h = (s_.lineClocks / 16) & 0xFF;
  return static_cast<uint16_t>(((v & 0xFF) << 8) | h);
}

int MegaDriveVDP::irqLevel() const {
  if (s_.vintPending && (s_.reg[1] & 0x20) != 0) return 6;
  if (s_.hintPending && (s_.reg[0] & 0x10) != 0) return 4;
  return 0;
}

void MegaDriveVDP::acknowledgeInterrupt(int level) {
  if (level == 6) s_.vintPending = false;
  if (level == 4) s_.hintPending = false;
}

uint32_t MegaDriveVDP::takeDmaStall() {
  const uint32_t cycles = s_.dmaStallClocks / 7;
  s_.dmaStallClocks = 0;
  return cycles;
}

// ---------------------------------------------------------------------------
// DMA
// ---------------------------------------------------------------------------

void MegaDriveVDP::startDMA() {
  if ((s_.reg[1] & 0x10) == 0) return;
  const int mode = s_.reg[23] >> 6;
  uint32_t length = s_.reg[19] | (static_cast<uint32_t>(s_.reg[20]) << 8);
  if (length == 0) length = 0x10000;
  if (mode < 2) {
    dmaFromMemory(length);
  } else if (mode == 2) {
    s_.dmaFillPending = true;
  } else {
    dmaCopy(length);
  }
}

void MegaDriveVDP::dmaFromMemory(uint32_t length) {
  uint32_t src = ((static_cast<uint32_t>(s_.reg[23]) & 0x7F) << 17) |
                 (static_cast<uint32_t>(s_.reg[22]) << 9) |
                 (static_cast<uint32_t>(s_.reg[21]) << 1);
  for (uint32_t i = 0; i < length; ++i) {
    const uint16_t w = dmaRead_ ? dmaRead_(src) : 0;
    writeMemory(w);
    src = (src & 0xFE0000U) | ((src + 2) & 0x1FFFFU);
  }
  const uint32_t wordSrc = src >> 1;
  s_.reg[21] = static_cast<uint8_t>(wordSrc);
  s_.reg[22] = static_cast<uint8_t>(wordSrc >> 8);
  s_.reg[19] = 0;
  s_.reg[20] = 0;
  const bool active = (s_.reg[1] & 0x40) != 0 && s_.line < activeLines();
  const uint32_t clocks = length * (active ? 213U : 17U);
  s_.dmaStallClocks += clocks;
  s_.dmaBusyClocks = static_cast<int>(clocks);
}

void MegaDriveVDP::dmaFill(uint16_t value, uint32_t length) {
  const uint8_t fill = static_cast<uint8_t>(value >> 8);
  for (uint32_t i = 0; i < length; ++i) {
    s_.vram[(s_.address ^ 1U) & 0xFFFF] = fill;
    advanceAddress();
  }
  s_.reg[19] = 0;
  s_.reg[20] = 0;
  const bool active = (s_.reg[1] & 0x40) != 0 && s_.line < activeLines();
  s_.dmaBusyClocks = static_cast<int>(length * (active ? 213U : 17U));
}

void MegaDriveVDP::dmaCopy(uint32_t length) {
  uint32_t src = s_.reg[21] | (static_cast<uint32_t>(s_.reg[22]) << 8);
  for (uint32_t i = 0; i < length; ++i) {
    s_.vram[s_.address & 0xFFFF] = s_.vram[src & 0xFFFF];
    src = (src + 1) & 0xFFFF;
    advanceAddress();
  }
  s_.reg[21] = static_cast<uint8_t>(src);
  s_.reg[22] = static_cast<uint8_t>(src >> 8);
  s_.reg[19] = 0;
  s_.reg[20] = 0;
  const bool active = (s_.reg[1] & 0x40) != 0 && s_.line < activeLines();
  s_.dmaBusyClocks = static_cast<int>(length * (active ? 213U : 17U));
}

// ---------------------------------------------------------------------------
// Timing
// ---------------------------------------------------------------------------

void MegaDriveVDP::startLine() {
  const int line = s_.line;
  const int active = activeLines();
  if (line == 0) {
    s_.vintFlag = false;
    s_.hintCounter = s_.reg[10];
  }
  if (line <= active) {
    if (--s_.hintCounter < 0) {
      s_.hintCounter = s_.reg[10];
      s_.hintPending = true;
    }
  } else {
    s_.hintCounter = s_.reg[10];
  }
  if (line == active) {
    s_.vintPending = true;
    s_.vintFlag = true;
    s_.z80IrqClocks = kClocksPerLine;
    if (frameReady_) frameReady_();
  }
}

void MegaDriveVDP::tick(uint32_t cpuCycles) {
  int clocks = static_cast<int>(cpuCycles * 7);
  while (clocks > 0) {
    const int step = std::min(clocks, kClocksPerLine - s_.lineClocks);
    s_.lineClocks += step;
    clocks -= step;
    s_.dmaBusyClocks = std::max(0, s_.dmaBusyClocks - step);
    s_.z80IrqClocks = std::max(0, s_.z80IrqClocks - step);
    if (s_.lineClocks >= kClocksPerLine) {
      if (s_.line < activeLines()) renderLine(s_.line);
      s_.lineClocks = 0;
      if (++s_.line >= totalLines()) s_.line = 0;
      startLine();
    }
  }
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------

uint16_t MegaDriveVDP::colorOf(uint8_t paletteIndex, int intensity) const {
  const uint16_t c = s_.cram[paletteIndex & 0x3F];
  auto channel = [intensity](unsigned v) {
    const unsigned level =
        intensity == 0 ? v : (intensity == 1 ? v * 2 : v + 7);
    return (level * 31 + 7) / 15;
  };
  const unsigned r = channel((c >> 1) & 7U);
  const unsigned g = channel((c >> 5) & 7U);
  const unsigned b = channel((c >> 9) & 7U);
  return static_cast<uint16_t>((b << 10) | (g << 5) | r);
}

void MegaDriveVDP::drawPlane(int y, bool planeA, int w,
                             std::array<uint8_t, 320> &out) {
  const int pw = planeCells(s_.reg[16]);
  const int ph = planeCells(s_.reg[16] >> 4);
  const uint32_t base = planeA
                            ? (static_cast<uint32_t>(s_.reg[2] & 0x38) << 10)
                            : (static_cast<uint32_t>(s_.reg[4] & 0x07) << 13);
  const uint32_t hbase = static_cast<uint32_t>(s_.reg[13] & 0x3F) << 10;
  const int hmode = s_.reg[11] & 3;
  uint32_t haddr = hbase;
  if (hmode == 2 || hmode == 1) haddr += static_cast<uint32_t>(y & 0xF8) * 4;
  if (hmode == 3) haddr += static_cast<uint32_t>(y) * 4;
  if (!planeA) haddr += 2;
  const int hs =
      ((s_.vram[haddr & 0xFFFF] << 8) | s_.vram[(haddr + 1) & 0xFFFF]) & 0x3FF;
  const int pxMask = pw * 8 - 1;
  const int pyMask = ph * 8 - 1;
  const bool columnScroll = (s_.reg[11] & 4) != 0;
  for (int x = 0; x < w; ++x) {
    int vsIndex = planeA ? 0 : 1;
    if (columnScroll) vsIndex += (x >> 4) * 2;
    const int vs = s_.vsram[static_cast<std::size_t>(vsIndex % 40)] & 0x3FF;
    const int py = (y + vs) & pyMask;
    const int px = (x - hs) & pxMask;
    const uint32_t addr =
        (base + 2U * static_cast<uint32_t>((py >> 3) * pw + (px >> 3))) &
        0xFFFF;
    const unsigned entry = static_cast<unsigned>((s_.vram[addr] << 8) |
                                                 s_.vram[(addr + 1) & 0xFFFF]);
    int ty = py & 7, tx = px & 7;
    if ((entry & 0x1000) != 0) ty = 7 - ty;
    if ((entry & 0x0800) != 0) tx = 7 - tx;
    const uint32_t ta =
        ((entry & 0x7FFU) * 32U + static_cast<uint32_t>(ty) * 4U +
         static_cast<uint32_t>(tx >> 1)) &
        0xFFFF;
    const uint8_t byte = s_.vram[ta];
    const unsigned idx = (tx & 1) != 0 ? (byte & 0xFU) : (byte >> 4U);
    out[static_cast<std::size_t>(x)] =
        idx == 0 ? 0
                 : static_cast<uint8_t>(((entry >> 15) << 7) |
                                        (((entry >> 13) & 3U) << 4) | idx);
  }
}

void MegaDriveVDP::drawWindow(int y, int w, std::array<uint8_t, 320> &out) {
  const bool h40 = (s_.reg[12] & 1) != 0;
  const int hpos = (s_.reg[17] & 0x1F) * 16;
  const bool hright = (s_.reg[17] & 0x80) != 0;
  const int vpos = (s_.reg[18] & 0x1F) * 8;
  const bool vdown = (s_.reg[18] & 0x80) != 0;
  const bool vWin = vdown ? y >= vpos : y < vpos;
  const uint32_t base = static_cast<uint32_t>(s_.reg[3] & (h40 ? 0x3C : 0x3E))
                        << 10;
  const int stride = h40 ? 64 : 32;
  for (int x = 0; x < w; ++x) {
    const bool hWin = hright ? x >= hpos : x < hpos;
    if (!vWin && !hWin) continue;
    const uint32_t addr =
        (base + 2U * static_cast<uint32_t>((y >> 3) * stride + (x >> 3))) &
        0xFFFF;
    const unsigned entry = static_cast<unsigned>((s_.vram[addr] << 8) |
                                                 s_.vram[(addr + 1) & 0xFFFF]);
    int ty = y & 7, tx = x & 7;
    if ((entry & 0x1000) != 0) ty = 7 - ty;
    if ((entry & 0x0800) != 0) tx = 7 - tx;
    const uint32_t ta =
        ((entry & 0x7FFU) * 32U + static_cast<uint32_t>(ty) * 4U +
         static_cast<uint32_t>(tx >> 1)) &
        0xFFFF;
    const uint8_t byte = s_.vram[ta];
    const unsigned idx = (tx & 1) != 0 ? (byte & 0xFU) : (byte >> 4U);
    out[static_cast<std::size_t>(x)] =
        idx == 0 ? 0
                 : static_cast<uint8_t>(((entry >> 15) << 7) |
                                        (((entry >> 13) & 3U) << 4) | idx);
  }
}

void MegaDriveVDP::drawSprites(int y, int w, std::array<uint8_t, 320> &out) {
  const bool h40 = (s_.reg[12] & 1) != 0;
  const uint32_t base = static_cast<uint32_t>(s_.reg[5] & (h40 ? 0x7E : 0x7F))
                        << 9;
  const int maxSprites = h40 ? 80 : 64;
  const int maxPerLine = h40 ? 20 : 16;
  struct Hit {
    uint32_t addr;
    int sy;
  };
  std::array<Hit, 20> hits{};
  int nHits = 0;
  auto word = [this](uint32_t a) {
    return static_cast<unsigned>((s_.vram[a & 0xFFFF] << 8) |
                                 s_.vram[(a + 1) & 0xFFFF]);
  };
  uint32_t index = 0;
  int visited = 0;
  do {
    const uint32_t addr = base + index * 8;
    const int sy = static_cast<int>(word(addr) & 0x3FF) - 128;
    const unsigned sizeLink = word(addr + 2);
    const int hCells = static_cast<int>((sizeLink >> 8) & 3U) + 1;
    if (y >= sy && y < sy + hCells * 8) {
      if (nHits == maxPerLine) {
        s_.spriteOverflow = true;
        break;
      }
      hits[static_cast<std::size_t>(nHits++)] = {addr, sy};
    }
    index = sizeLink & 0x7F;
    ++visited;
  } while (index != 0 && visited < maxSprites);

  int cellsLeft = w / 8;
  for (int h = 0; h < nHits && cellsLeft > 0; ++h) {
    const uint32_t addr = hits[static_cast<std::size_t>(h)].addr;
    const int sy = hits[static_cast<std::size_t>(h)].sy;
    const unsigned sizeLink = word(addr + 2);
    const unsigned attr = word(addr + 4);
    const int xraw = static_cast<int>(word(addr + 6) & 0x1FF);
    if (xraw == 0 && h > 0) break;  // x = 0 masks the remaining sprites.
    const int sx = xraw - 128;
    const int hCells = static_cast<int>((sizeLink >> 8) & 3U) + 1;
    const int wCells = static_cast<int>((sizeLink >> 10) & 3U) + 1;
    int row = y - sy;
    if ((attr & 0x1000) != 0) row = hCells * 8 - 1 - row;
    const unsigned pal = (attr >> 13) & 3U;
    const unsigned prio = attr >> 15;
    const int drawCells = std::min(wCells, cellsLeft);
    cellsLeft -= wCells;
    for (int px = 0; px < drawCells * 8; ++px) {
      const int x = sx + px;
      if (x < 0 || x >= w) continue;
      int col = px;
      if ((attr & 0x0800) != 0) col = wCells * 8 - 1 - px;
      const uint32_t tile =
          ((attr & 0x7FFU) +
           static_cast<uint32_t>((col >> 3) * hCells + (row >> 3))) &
          0x7FF;
      const uint32_t ta = (tile * 32U + static_cast<uint32_t>(row & 7) * 4U +
                           static_cast<uint32_t>((col & 7) >> 1)) &
                          0xFFFF;
      const uint8_t byte = s_.vram[ta];
      const unsigned idx = ((col & 7) & 1) != 0 ? (byte & 0xFU) : (byte >> 4U);
      if (idx == 0) continue;
      uint8_t &dst = out[static_cast<std::size_t>(x)];
      if ((dst & 0x0F) != 0) {
        s_.spriteCollision = true;
        continue;
      }
      dst = static_cast<uint8_t>((prio << 7) | (pal << 4) | idx);
    }
  }
}

void MegaDriveVDP::renderLine(int y) {
  const int w = width();
  uint16_t *row = &fb_[static_cast<std::size_t>(y) * kMaxWidth];
  const uint8_t backdrop = s_.reg[7] & 0x3F;
  if ((s_.reg[1] & 0x40) == 0) {
    const uint16_t c = colorOf(backdrop, 1);
    for (int x = 0; x < w; ++x) row[x] = c;
    return;
  }
  std::array<uint8_t, 320> a{}, b{}, s{};
  drawPlane(y, false, w, b);
  drawPlane(y, true, w, a);
  drawWindow(y, w, a);
  drawSprites(y, w, s);
  const bool sh = (s_.reg[12] & 0x08) != 0;
  for (int x = 0; x < w; ++x) {
    const std::size_t i = static_cast<std::size_t>(x);
    const std::array<uint8_t, 3> layers = {b[i], a[i], s[i]};
    uint8_t best = backdrop;
    bool bestHigh = false;
    int op = 0;
    for (int pass = 0; pass < 2; ++pass) {
      for (int l = 0; l < 3; ++l) {
        const uint8_t v = layers[static_cast<std::size_t>(l)];
        if ((v & 0x0F) == 0 || (v >> 7) != pass) continue;
        if (l == 2 && sh && (v & 0x30) == 0x30 && (v & 0x0F) >= 14) {
          op = (v & 0x0F) == 14 ? 1 : 2;
          continue;
        }
        best = v & 0x3F;
        bestHigh = pass == 1;
      }
    }
    int intensity = 1;
    if (sh) {
      intensity = bestHigh ? 1 : 0;
      if (op == 1) intensity = std::min(2, intensity + 1);
      if (op == 2) intensity = 0;
    }
    row[x] = colorOf(best, intensity);
  }
}

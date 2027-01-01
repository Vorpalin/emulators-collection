#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>

#include "emulators/bus/gba_bus/GBABus.hh"

namespace {
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

void testWorkRamAndMirrors() {
  GBABus bus;
  bus.write8(0x02000000u, 0x12);
  require(bus.read8(0x02000000u) == 0x12, "EWRAM stores bytes");
  require(bus.read8(0x02040000u) == 0x12, "EWRAM mirrors across 256 KiB");
  bus.write32(0x03007FFCu, 0xA1B2C3D4u);
  require(bus.read32(0x03007FFCu) == 0xA1B2C3D4u,
          "IWRAM supports aligned word access at its end");
  require(bus.read8(0x0300FFFCu) == 0xD4,
          "IWRAM mirrors throughout its 16 MiB window");
}

void testVideoMemory() {
  GBABus bus;
  bus.write16(0x05000000u, 0x7C1Fu);
  require(bus.read16(0x05000000u) == 0x7C1Fu, "palette RAM stores halfwords");
  bus.write32(0x05000004u, 0x12345678u);
  require(bus.read32(0x05000004u) == 0x12345678u,
          "palette RAM preserves both halfwords of a word write");
  bus.write8(0x06000000u, 0x5A);
  require(bus.read8(0x06000000u) == 0x5A && bus.read8(0x06000001u) == 0x5A,
          "VRAM byte writes replicate across a halfword");
  bus.write16(0x06018000u, 0x1234u);
  require(bus.read16(0x06010000u) == 0x1234u,
          "upper VRAM region mirrors the 32 KiB hole");
  bus.write16(0x07000000u, 0xABCDu);
  require(bus.read16(0x07000000u) == 0xABCDu, "OAM stores halfwords");
}

void testRomAndBios() {
  GBABus bus;
  std::array<uint8_t, GBABus::kBiosSize> bios{};
  bios[0] = 0x11;
  bios[1] = 0x22;
  bios[2] = 0x33;
  bios[3] = 0x44;
  require(bus.loadBios(bios.data(), bios.size()), "accepts a 16 KiB BIOS");
  require(!bus.loadBios(bios.data(), bios.size() - 1),
          "rejects a partial BIOS");
  bus.cpu().setReg(ARM7TDMI::kPc, 0);
  require(bus.read32(0) == 0x44332211u,
          "BIOS is readable while executing in BIOS");

  const std::array<uint8_t, 4> rom{0x78, 0x56, 0x34, 0x12};
  require(bus.loadRom(rom.data(), rom.size(), GBABus::SaveType::kSram),
          "loads a cartridge image");
  require(bus.read32(0x08000000u) == 0x12345678u, "maps cartridge ROM");
  require(bus.read8(0x08000004u) == 0x02,
          "reads past the ROM return the halfword address");
  require(bus.read32(0x0A000000u) == 0x12345678u, "mirrors the ROM window");
}

void testEeprom() {
  GBABus bus;
  const std::array<uint8_t, 1> rom{0};
  require(bus.loadRom(rom.data(), rom.size(), GBABus::SaveType::kEeprom512B),
          "loads EEPROM cartridge");
  const auto send = [&bus](uint16_t bit) { bus.write16(0x0DFFFF00u, bit); };
  send(1);
  send(0);  // WRITE command (10b).
  for (int bit = 5; bit >= 0; --bit)
    send(static_cast<uint16_t>((3u >> bit) & 1u));
  constexpr uint64_t payload = 0xA55A3CC3F00F9696ull;
  for (int bit = 63; bit >= 0; --bit)
    send(static_cast<uint16_t>((payload >> bit) & 1u));
  send(0);  // Stop bit.

  send(1);
  send(1);  // READ command (11b).
  for (int bit = 5; bit >= 0; --bit)
    send(static_cast<uint16_t>((3u >> bit) & 1u));
  send(0);
  for (int i = 0; i < 4; ++i) (void)bus.read16(0x0DFFFF00u);
  uint64_t actual = 0;
  for (int i = 0; i < 64; ++i)
    actual = (actual << 1u) | (bus.read16(0x0DFFFF00u) & 1u);
  require(actual == payload, "EEPROM serial block write/read round-trips");
}

void testEepromCapacityDetection() {
  GBABus bus;
  const std::array<uint8_t, 1> rom{0};
  require(bus.loadRom(rom.data(), rom.size(), GBABus::SaveType::kEepromAuto),
          "loads an EEPROM with deferred capacity detection");
  require(bus.saveData().size() == 0x2000u,
          "keeps enough storage until the EEPROM protocol is identified");
  require(bus.configureEepromFromDmaCount(73u),
          "detects 512-byte EEPROM from its write DMA length");
  require(bus.saveData().size() == 0x200u,
          "shrinks storage to the 512-byte EEPROM capacity");
  require(bus.configureEepromFromDmaCount(81u),
          "detects 8-KiB EEPROM from its write DMA length");
  require(bus.saveData().size() == 0x2000u,
          "expands storage to the 8-KiB EEPROM capacity");
  require(!bus.configureEepromFromDmaCount(32u),
          "ignores unrelated DMA transfer lengths");
}

void testSramAndFlash() {
  GBABus bus;
  const std::array<uint8_t, 1> rom{0};
  require(bus.loadRom(rom.data(), rom.size(), GBABus::SaveType::kSram),
          "loads SRAM cartridge");
  bus.write8(0x0E000123u, 0x5A);
  require(bus.read8(0x0E000123u) == 0x5A, "SRAM is byte-addressable");

  require(bus.loadRom(rom.data(), rom.size(), GBABus::SaveType::kFlash128K),
          "loads Flash cartridge");
  bus.write8(0x0E005555u, 0xAA);
  bus.write8(0x0E002AAAu, 0x55);
  bus.write8(0x0E005555u, 0xA0);
  bus.write8(0x0E000010u, 0x0F);
  require(bus.read8(0x0E000010u) == 0x0F, "Flash byte program command works");
  bus.write8(0x0E005555u, 0xAA);
  bus.write8(0x0E002AAAu, 0x55);
  bus.write8(0x0E005555u, 0xB0);
  bus.write8(0x0E000000u, 1);
  bus.write8(0x0E005555u, 0xAA);
  bus.write8(0x0E002AAAu, 0x55);
  bus.write8(0x0E005555u, 0xA0);
  bus.write8(0x0E000010u, 0xF0);
  require(bus.read8(0x0E000010u) == 0xF0, "Flash bank switching works");
}

void testHalfwordBusTransactions() {
  GBABus bus;
  bus.write16(0x03000000u, 0x1234u);
  const uint64_t before = bus.accessCycles();
  require(bus.read16(0x03000000u) == 0x1234u,
          "halfword read returns the aligned IWRAM value");
  require(bus.accessCycles() - before == 1u,
          "halfword read charges one IWRAM bus transaction");
  require(bus.read16(0x03000001u) == 0x3412u,
          "odd halfword reads rotate the aligned bus value");
}

void testDirectSoundFifoApi() {
  GBABus bus;
  bus.write32(0x040000A0u, 0x44332211u);
  require(bus.soundFifoLevel(0) == 4u,
          "FIFO A accepts four bytes from a word write");
  require(bus.popSoundFifo(0) == 0x11 && bus.popSoundFifo(0) == 0x22 &&
              bus.popSoundFifo(0) == 0x33 && bus.popSoundFifo(0) == 0x44,
          "FIFO A preserves little-endian byte order");
  bus.write16(0x040000A0u, 0xBBAAu);
  require(bus.soundFifoLevel(0) == 0u,
          "halfword writes do not feed Direct Sound FIFO");
  for (unsigned i = 0; i < 10; ++i) bus.write32(0x040000A4u, 0x01020304u);
  require(bus.soundFifoLevel(1) == 32u, "FIFO B saturates at 32 bytes");
  bus.write32(0x040000A4u, 0xFFFFFFFFu);
  require(bus.soundFifoLevel(1) == 32u,
          "FIFO B does not overwrite unread samples when full");
  const auto saved = bus.soundFifoState();
  bus.clearSoundFifo(1);
  require(bus.soundFifoLevel(1) == 0u, "FIFO reset empties its queue");
  require(bus.restoreSoundFifoState(saved) && bus.soundFifoLevel(1) == 32u,
          "FIFO state can be restored for save states");
}

void testThumbFetchUsesSingleHalfwordBusCycle() {
  GBABus bus;
  const std::array<uint8_t, 4> rom{0x2A, 0x20, 0x00, 0x00};  // MOV r0,#42
  require(bus.loadRom(rom.data(), rom.size(), GBABus::SaveType::kNone),
          "loads Thumb fetch ROM");
  bus.cpu().setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem) |
                    ARM7TDMI::kFlagT);
  bus.cpu().setReg(ARM7TDMI::kPc, 0x08000000u);
  const auto before = bus.accessCycles();
  bus.cpu().step();
  require(bus.cpu().reg(0) == 42u,
          "Thumb fetch executes the expected halfword");
  require(bus.accessCycles() - before == 4u,
          "Thumb fetch performs one 16-bit Game Pak transaction");
}

void testInterruptControllerDrivesCpu() {
  GBABus bus;
  bus.cpu().setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
  bus.cpu().setReg(ARM7TDMI::kPc, 0x08000000u);
  const std::array<uint8_t, 4> rom{0x00, 0x00, 0xA0, 0xE1};  // MOV r0,r0
  require(bus.loadRom(rom.data(), rom.size(), GBABus::SaveType::kNone),
          "loads IRQ test ROM");
  bus.cpu().setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSystem));
  bus.cpu().setReg(ARM7TDMI::kPc, 0x08000000u);
  bus.write16(0x04000200u, 0x0001u);  // IE: VBlank
  bus.write16(0x04000208u, 0x0001u);  // IME
  bus.requestInterrupt(0x0001u);      // IF
  require(bus.cpu().irqLine(),
          "enabled pending interrupt asserts the CPU IRQ line");
  bus.cpu().step();
  require(bus.cpu().mode() == ARM7TDMI::Mode::kIrq &&
              bus.cpu().reg(ARM7TDMI::kPc) == 0x18u,
          "GBA interrupt controller enters the ARM IRQ vector");
  bus.write16(0x04000202u, 0x0001u);
  require(!bus.cpu().irqLine(), "acknowledging IF deasserts the CPU IRQ line");
}

void testIoSideEffectsAndWaitStates() {
  GBABus bus;
  bus.requestInterrupt(0x0005u);
  require(bus.read16(0x04000202u) == 0x0005u,
          "hardware IRQ requests set IF bits");
  bus.write16(0x04000202u, 0x0001u);
  require(bus.read16(0x04000202u) == 0x0004u,
          "IF writes acknowledge only written bits");
  bus.write16(0x04000130u, 0);
  require(bus.read16(0x04000130u) == 0x03FFu,
          "KEYINPUT is read-only and defaults released");
  bus.write16(0x04000100u, 0xFFFEu);
  bus.setTimerCounter(0, 0x0001u);
  require(bus.timerReload(0) == 0xFFFEu && bus.read16(0x04000100u) == 0x0001u,
          "timer reload storage is independent from the visible live counter");

  const std::array<uint8_t, 8> rom{};
  require(bus.loadRom(rom.data(), rom.size(), GBABus::SaveType::kNone),
          "loads timing ROM");
  const uint64_t before = bus.accessCycles();
  (void)bus.read32(0x08000000u);
  const uint64_t first = bus.accessCycles() - before;
  (void)bus.read32(0x08000004u);
  const uint64_t second = bus.accessCycles() - before - first;
  require(first == 6u && second == 4u,
          "Game Pak sequential reads use shorter wait states");

  GBABus configured;
  require(configured.loadRom(rom.data(), rom.size(), GBABus::SaveType::kNone),
          "loads WAITCNT timing ROM");
  configured.write16(0x04000204u, 0x0014u);  // WS0 first=3, sequential=1.
  const uint64_t configuredStart = configured.accessCycles();
  (void)configured.read32(0x08000000u);
  require(configured.accessCycles() - configuredStart == 4u,
          "WAITCNT changes Game Pak first and sequential access timing");
}

}  // namespace

int main() {
  try {
    testWorkRamAndMirrors();
    testDirectSoundFifoApi();
    testHalfwordBusTransactions();
    testVideoMemory();
    testRomAndBios();
    testSramAndFlash();
    testEeprom();
    testEepromCapacityDetection();
    testIoSideEffectsAndWaitStates();
    testInterruptControllerDrivesCpu();
    testThumbFetchUsesSingleHalfwordBusCycle();
  } catch (const std::exception& error) {
    std::cerr << "FAIL: " << error.what() << '\n';
    return 1;
  }
  std::cout << "GBA bus tests passed\n";
  return 0;
}

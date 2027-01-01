#include "emulators/bus/nds_bus/NDSBus.hh"

#include <cassert>
#include <cstdint>

int main() {
  NDSBus bus;
  using Cpu = NDSBus::Cpu;

  // Main RAM is visible to both processors and supports little-endian access.
  bus.write32(Cpu::Arm9, NDSBus::kMainRamBase + 0x10u, 0x12345678u);
  assert(bus.read32(Cpu::Arm7, NDSBus::kMainRamBase + 0x10u) == 0x12345678u);
  assert(bus.read8(Cpu::Arm7, NDSBus::kMainRamBase + 0x10u) == 0x78u);

  // WRAMCNT=0 assigns all shared WRAM to ARM9.
  bus.write16(Cpu::Arm9, NDSBus::kSharedWramBase + 0x20u, 0xABCDu);
  assert(bus.read16(Cpu::Arm9, NDSBus::kSharedWramBase + 0x20u) == 0xABCDu);
  assert(bus.read16(Cpu::Arm7, NDSBus::kSharedWramBase + 0x20u) == 0xFFFFu);

  // WRAMCNT=1 splits the banks: lower 16 KiB ARM9, upper 16 KiB ARM7.
  bus.write8(Cpu::Arm9, 0x04000247u, 1u);
  bus.write8(Cpu::Arm9, NDSBus::kSharedWramBase, 0x11u);
  bus.write8(Cpu::Arm7, NDSBus::kSharedWramBase, 0x22u);
  assert(bus.read8(Cpu::Arm9, NDSBus::kSharedWramBase) == 0x11u);
  assert(bus.read8(Cpu::Arm7, NDSBus::kSharedWramBase) == 0x22u);
  assert(bus.read8(Cpu::Arm9, 0x04000247u) == 1u);

  // WRAMCNT=2 assigns all shared WRAM to ARM7.
  bus.setSharedWramControl(2u);
  bus.write8(Cpu::Arm7, NDSBus::kSharedWramBase + 0x30u, 0x5Au);
  assert(bus.read8(Cpu::Arm7, NDSBus::kSharedWramBase + 0x30u) == 0x5Au);
  assert(bus.read8(Cpu::Arm9, NDSBus::kSharedWramBase + 0x30u) == 0xFFu);

  // ARM7 private WRAM is not visible through the ARM9 bus.
  bus.write8(Cpu::Arm7, NDSBus::kArm7WramBase, 0xA5u);
  assert(bus.read8(Cpu::Arm7, NDSBus::kArm7WramBase) == 0xA5u);
  assert(bus.read8(Cpu::Arm9, NDSBus::kArm7WramBase) == 0xFFu);

  // VRAM A is independently backed and exposed in the ARM9 LCDC window
  // only when enabled with MST=0. ARM7 does not see this mapping.
  bus.write8(Cpu::Arm9, 0x04000240u, 0x80u);
  bus.write32(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x10u, 0x1234ABCDu);
  assert(bus.read32(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x10u) ==
         0x1234ABCDu);
  assert(bus.read32(Cpu::Arm7, NDSBus::kLcdcVramBase + 0x10u) ==
         0xFFFFFFFFu);

  // Disabling A removes its mapping; bank B can then occupy the same LCDC
  // window without exposing A's physical contents.
  bus.write8(Cpu::Arm9, 0x04000240u, 0u);
  bus.write8(Cpu::Arm9, 0x04000241u, 0x80u);
  assert(bus.read32(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x10u) == 0u);
  bus.write8(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x10u, 0x5Au);
  assert(bus.read8(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x10u) == 0x5Au);

  // A-D offset selection moves a 128 KiB bank to the selected LCDC slot.
  bus.write8(Cpu::Arm9, 0x04000241u, 0x88u);
  bus.write8(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x20010u, 0xC3u);
  assert(bus.read8(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x20010u) == 0xC3u);
  assert(bus.read8(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x10u) == 0xFFu);

  assert(bus.read8(Cpu::Arm9, 0x01000000u) == 0xFFu);

  bus.reset();
  assert(bus.sharedWramControl() == 0u);
  assert(bus.read32(Cpu::Arm9, NDSBus::kMainRamBase + 0x10u) == 0u);
  assert(bus.read16(Cpu::Arm9, NDSBus::kSharedWramBase + 0x20u) == 0u);
  assert(bus.read8(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x20010u) == 0xFFu);
  return 0;
}

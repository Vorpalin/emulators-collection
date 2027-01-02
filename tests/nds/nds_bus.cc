#include "emulators/bus/nds_bus/NDSBus.hh"

#include <cassert>
#include <cstdint>

int main() {
  NDSBus bus;
  using Cpu = NDSBus::Cpu;

  // The shared bus reports non-sequential and sequential wait-state costs.
  unsigned observedWait = 0u;
  bus.setAccessObserver([&](Cpu, uint32_t, unsigned, bool, unsigned wait) {
    observedWait = wait;
  });
  (void)bus.read32(Cpu::Arm9, NDSBus::kMainRamBase + 0x10u);
  assert(observedWait == 6u);
  (void)bus.read32(Cpu::Arm9, NDSBus::kMainRamBase + 0x14u);
  assert(observedWait == 1u);
  (void)bus.read32(Cpu::Arm9, NDSBus::kSharedWramBase);
  assert(observedWait == 1u);
  (void)bus.read32(Cpu::Arm9, 0x08000000u);
  assert(observedWait == 8u);
  bus.setAccessObserver({});

  // Main RAM is visible to both processors and supports little-endian access.
  bus.write32(Cpu::Arm9, NDSBus::kMainRamBase + 0x10u, 0x12345678u);
  assert(bus.read32(Cpu::Arm7, NDSBus::kMainRamBase + 0x10u) == 0x12345678u);
  assert(bus.read8(Cpu::Arm7, NDSBus::kMainRamBase + 0x10u) == 0x78u);

  // WRAMCNT=0 assigns all shared WRAM to ARM9.
  bus.write16(Cpu::Arm9, NDSBus::kSharedWramBase + 0x20u, 0xABCDu);
  assert(bus.read16(Cpu::Arm9, NDSBus::kSharedWramBase + 0x20u) == 0xABCDu);
  assert(bus.read16(Cpu::Arm7, NDSBus::kSharedWramBase + 0x20u) == 0xFFFFu);

  // WRAMCNT=1 maps the first 16 KiB to ARM9 and the second to ARM7.
  bus.write8(Cpu::Arm9, 0x04000247u, 1u);
  bus.write8(Cpu::Arm9, NDSBus::kSharedWramBase + 0x20u, 0x11u);
  bus.write8(Cpu::Arm7, NDSBus::kSharedWramBase + 0x4020u, 0x22u);
  assert(bus.read8(Cpu::Arm9, NDSBus::kSharedWramBase + 0x20u) == 0x11u);
  assert(bus.read8(Cpu::Arm7, NDSBus::kSharedWramBase + 0x4020u) == 0x22u);
  assert(bus.read8(Cpu::Arm7, NDSBus::kSharedWramBase + 0x20u) == 0xFFu);
  assert(bus.read8(Cpu::Arm9, NDSBus::kSharedWramBase + 0x4020u) == 0xFFu);
  assert(bus.read8(Cpu::Arm9, 0x04000247u) == 1u);
  // ARM7 cannot reconfigure WRAMCNT.
  bus.write8(Cpu::Arm7, 0x04000247u, 2u);
  assert(bus.read8(Cpu::Arm9, 0x04000247u) == 1u);

  // WRAMCNT=2 assigns all shared WRAM to ARM7.
  bus.setSharedWramControl(2u);
  bus.write8(Cpu::Arm7, NDSBus::kSharedWramBase + 0x30u, 0x5Au);
  assert(bus.read8(Cpu::Arm7, NDSBus::kSharedWramBase + 0x30u) == 0x5Au);
  assert(bus.read8(Cpu::Arm9, NDSBus::kSharedWramBase + 0x30u) == 0xFFu);

  // WRAMCNT=3 reverses the split: ARM7 lower, ARM9 upper.
  bus.setSharedWramControl(3u);
  bus.write8(Cpu::Arm7, NDSBus::kSharedWramBase + 0x40u, 0x63u);
  bus.write8(Cpu::Arm9, NDSBus::kSharedWramBase + 0x4040u, 0x74u);
  assert(bus.read8(Cpu::Arm7, NDSBus::kSharedWramBase + 0x40u) == 0x63u);
  assert(bus.read8(Cpu::Arm9, NDSBus::kSharedWramBase + 0x4040u) == 0x74u);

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

  // Disabling A removes its mapping. Every bank keeps its own fixed LCDC
  // address, so enabling B does not expose anything at A's address.
  bus.write8(Cpu::Arm9, 0x04000240u, 0u);
  bus.write8(Cpu::Arm9, 0x04000241u, 0x80u);
  assert(bus.read32(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x10u) == 0xFFFFFFFFu);
  assert(bus.read32(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x20010u) == 0u);

  // The VRAMCNT offset field has no effect in LCDC mode.
  bus.write8(Cpu::Arm9, 0x04000241u, 0x88u);
  bus.write8(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x20010u, 0xC3u);
  assert(bus.read8(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x20010u) == 0xC3u);

  // ARM9 BG and OBJ windows are independently selected by VRAMCNT.
  bus.write8(Cpu::Arm9, 0x04000240u, 0x81u); // A -> main-engine BG slot 0
  bus.write8(Cpu::Arm9, 0x06000020u, 0xA1u);
  assert(bus.read8(Cpu::Arm9, 0x06000020u) == 0xA1u);
  bus.write8(Cpu::Arm9, 0x04000240u, 0x82u); // A -> main-engine OBJ slot 0
  bus.write8(Cpu::Arm9, 0x06400020u, 0xB2u);
  assert(bus.read8(Cpu::Arm9, 0x06400020u) == 0xB2u);

  // Bank C can be assigned to ARM7 VRAM; VRAMSTAT is visible at 04000240
  // on ARM7, while ARM9 still sees its VRAMCNT_A register at that address.
  bus.write8(Cpu::Arm9, 0x04000242u, 0x82u);
  bus.write8(Cpu::Arm7, 0x06000030u, 0xC3u);
  assert(bus.read8(Cpu::Arm7, 0x06000030u) == 0xC3u);
  assert(bus.read8(Cpu::Arm7, 0x04000240u) == 0x01u);
  assert(bus.read8(Cpu::Arm9, 0x04000240u) == 0x82u);
  bus.write8(Cpu::Arm9, 0x04000242u, 0x89u); // C -> BG slot 1
  bus.write8(Cpu::Arm9, 0x06020030u, 0xD4u);
  assert(bus.read8(Cpu::Arm9, 0x06020030u) == 0xD4u);
  assert(bus.read8(Cpu::Arm7, 0x04000240u) == 0x00u);

  // D, H and I expose the secondary engine BG/OBJ regions.
  bus.write8(Cpu::Arm9, 0x04000243u, 0x84u); // D -> B OBJ
  bus.write8(Cpu::Arm9, 0x06600040u, 0xE5u);
  assert(bus.read8(Cpu::Arm9, 0x06600040u) == 0xE5u);
  bus.write8(Cpu::Arm9, 0x04000248u, 0x81u); // H -> B BG
  bus.write8(Cpu::Arm9, 0x06200040u, 0xF6u);
  assert(bus.read8(Cpu::Arm9, 0x06200040u) == 0xF6u);
  bus.write8(Cpu::Arm9, 0x04000243u, 0u); // release D's B-OBJ mapping
  bus.write8(Cpu::Arm9, 0x04000249u, 0x82u); // I -> B OBJ
  bus.write8(Cpu::Arm9, 0x06600050u, 0x17u);
  assert(bus.read8(Cpu::Arm9, 0x06600050u) == 0x17u);

  // Texture and texture-palette banks are exposed through graphics-side
  // accessors rather than the ARM9 CPU address space.
  bus.write8(Cpu::Arm9, 0x04000240u, 0x83u); // A -> texture slot 0
  bus.writeVramBankByte(0u, 0x123u, 0x28u);
  assert(bus.readTextureVramByte(0u, 0x123u) == 0x28u);
  bus.write8(Cpu::Arm9, 0x04000244u, 0x83u); // E -> texture palette
  bus.writeVramBankByte(4u, 0x234u, 0x39u);
  assert(bus.readTexturePaletteByte(0u, 0x234u) == 0x39u);
  bus.write8(Cpu::Arm9, 0x04000245u, 0x93u); // F -> texture palette slot 4
  bus.writeVramBankByte(5u, 0x345u, 0x4Au);
  assert(bus.readTexturePaletteByte(4u, 0x345u) == 0x4Au);
  // Extended palettes have independent engine BG/OBJ mappings.
  bus.write8(Cpu::Arm9, 0x04000244u, 0x84u); // E -> A BG extended palette
  bus.writeVramBankByte(4u, 0x4001u, 0x5Bu); // slot 2 starts at 8 KiB * 2
  assert(bus.readExtendedPaletteByte(false, false, 2u, 1u) == 0x5Bu);
  bus.write8(Cpu::Arm9, 0x04000244u, 0u); // release E's A BG ext-palette mapping
  bus.write8(Cpu::Arm9, 0x04000245u, 0x8Cu); // F -> A BG ext-palette slot 2
  bus.writeVramBankByte(5u, 0x0012u, 0x6Cu);
  assert(bus.readExtendedPaletteByte(false, false, 2u, 0x12u) == 0x6Cu);
  bus.write8(Cpu::Arm9, 0x04000245u, 0x95u); // F -> A OBJ ext palette
  bus.writeVramBankByte(5u, 0x0023u, 0x7Du);
  assert(bus.readExtendedPaletteByte(false, true, 0u, 0x23u) == 0x7Du);
  bus.write8(Cpu::Arm9, 0x04000248u, 0x82u); // H -> B BG ext palette
  bus.writeVramBankByte(7u, 0x401u, 0x8Eu);
  assert(bus.readExtendedPaletteByte(true, false, 0u, 0x401u) == 0x8Eu);
  bus.write8(Cpu::Arm9, 0x04000249u, 0x83u); // I -> B OBJ ext palette
  bus.writeVramBankByte(8u, 0x321u, 0x9Fu);
  assert(bus.readExtendedPaletteByte(true, true, 0u, 0x321u) == 0x9Fu);

  // Palette RAM byte writes replicate across the addressed halfword, while
  // OAM byte writes are ignored and halfword writes are retained.
  bus.write16(Cpu::Arm9, 0x05000000u, 0x1234u);
  assert(bus.read16(Cpu::Arm9, 0x05000000u) == 0x1234u);
  bus.write8(Cpu::Arm9, 0x05000002u, 0x56u);
  assert(bus.read16(Cpu::Arm9, 0x05000002u) == 0x5656u);
  bus.write8(Cpu::Arm9, 0x07000000u, 0xAAu);
  assert(bus.read16(Cpu::Arm9, 0x07000000u) == 0u);
  bus.write16(Cpu::Arm9, 0x07000000u, 0xBEEFu);
  assert(bus.read16(Cpu::Arm9, 0x07000000u) == 0xBEEFu);


  assert(bus.read8(Cpu::Arm9, 0x01000000u) == 0xFFu);

  bus.reset();
  assert(bus.sharedWramControl() == 0u);
  assert(bus.read32(Cpu::Arm9, NDSBus::kMainRamBase + 0x10u) == 0u);
  assert(bus.read16(Cpu::Arm9, NDSBus::kSharedWramBase + 0x20u) == 0u);
  assert(bus.read8(Cpu::Arm9, NDSBus::kLcdcVramBase + 0x20010u) == 0xFFu);
  return 0;
}

#include "emulators/bus/nds_arm9_memory/NDSARM9Memory.hh"

#include <cassert>
#include <cstdint>

int main() {
  NDSBus bus;
  NDSCP15 cp15;
  NDSARM9Memory memory(bus, cp15);

  constexpr uint32_t ram = NDSBus::kMainRamBase;
  memory.write32(ram, 0x12345678u);
  assert(memory.read32(ram) == 0x12345678u);
  assert(memory.fetch32(ram) == 0x12345678u);

  // Ordinary memory accesses retain the bus's native access widths.
  memory.write16(ram + 4u, 0xABCDu);
  assert(memory.read16(ram + 4u) == 0xABCDu);
  memory.write32(ram + 8u, 0x89ABCDEFu);
  assert(memory.read32(ram + 8u) == 0x89ABCDEFu);

  // Enable the fixed 32 KiB ITCM at address zero.
  cp15.writeRegister(0, 1, 0, 0,
                     NDSCP15::kControlITCMEnable);
  memory.write32(0, 0xE3A0002Au);
  assert(memory.read32(0) == 0xE3A0002Au);
  assert(memory.fetch32(0) == 0xE3A0002Au);
  assert(bus.read32(NDSBus::Cpu::Arm9, 0) == 0xFFFFFFFFu);

  // Configure a 16 KiB DTCM window at 0x027C0000.
  cp15.writeRegister(0, 9, 1, 0, 0x027C0000u | (5u << 1u));
  cp15.writeRegister(0, 1, 0, 0,
                     NDSCP15::kControlITCMEnable |
                         NDSCP15::kControlDTCMEnable);
  memory.write16(0x027C0002u, 0xBEEFu);
  assert(memory.read16(0x027C0002u) == 0xBEEFu);
  assert(bus.read16(NDSBus::Cpu::Arm9, 0x027C0002u) == 0u);

  // Configure MPU region 1 for main RAM, with full privileged/user access.
  // Cache and write-buffer attributes are independently selected by c2/c3.
  cp15.writeRegister(0, 6, 1, 0, 0x02000000u | (0x15u << 1u) | 1u);
  cp15.writeRegister(0, 5, 0, 2, 0x00000030u); // region 1 AP=11
  cp15.writeRegister(0, 5, 0, 3, 0x00000030u);
  cp15.writeRegister(0, 1, 0, 0,
                     1u | NDSCP15::kControlITCMEnable |
                         NDSCP15::kControlDTCMEnable |
                         (1u << 2u) | (1u << 12u));
  cp15.writeRegister(0, 2, 0, 0, 1u << 0u); // D-cacheable area 0
  cp15.writeRegister(0, 2, 0, 1, 1u << 0u); // I-cacheable area 0
  cp15.writeRegister(0, 3, 0, 0, 1u << 0u); // bufferable area 0

  // I-cache holds a fetched line until the matching maintenance operation.
  bus.write32(NDSBus::Cpu::Arm9, ram + 0x100u, 0xE3A00011u);
  assert(memory.fetch32(ram + 0x100u) == 0xE3A00011u);
  bus.write32(NDSBus::Cpu::Arm9, ram + 0x100u, 0xE3A00022u);
  assert(memory.fetch32(ram + 0x100u) == 0xE3A00011u);
  cp15.writeRegister(0, 7, 5, 1, ram + 0x100u); // invalidate I-cache line
  assert(memory.fetch32(ram + 0x100u) == 0xE3A00022u);

  // D-cache write-back keeps dirty data private until clean + buffer drain.
  (void)memory.read32(ram + 0x200u); // allocate the line on a read miss
  memory.write32(ram + 0x200u, 0xCAFEBABEu);
  assert(memory.read32(ram + 0x200u) == 0xCAFEBABEu);
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x200u) != 0xCAFEBABEu);
  cp15.writeRegister(0, 7, 10, 1, ram + 0x200u); // clean D-cache line
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x200u) != 0xCAFEBABEu);
  cp15.writeRegister(0, 7, 10, 4, 0u); // drain 16-entry write buffer
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x200u) == 0xCAFEBABEu);

  // Clean+flush by address writes dirty data back, queues it, then
  // invalidates the line; a subsequent access must refill from memory.
  (void)memory.read32(ram + 0x280u);
  memory.write32(ram + 0x280u, 0x55AA33CCu);
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x280u) != 0x55AA33CCu);
  cp15.writeRegister(0, 7, 14, 1, ram + 0x280u); // clean+flush D-cache line
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x280u) != 0x55AA33CCu);
  cp15.writeRegister(0, 7, 10, 4, 0u);
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x280u) == 0x55AA33CCu);
  assert(memory.read32(ram + 0x280u) == 0x55AA33CCu);

  // Plain D-cache invalidation discards dirty data without a writeback.
  (void)memory.read32(ram + 0x2C0u);
  memory.write32(ram + 0x2C0u, 0xDEADC0DEu);
  cp15.writeRegister(0, 7, 6, 1, ram + 0x2C0u); // invalidate only
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x2C0u) != 0xDEADC0DEu);
  assert(memory.read32(ram + 0x2C0u) != 0xDEADC0DEu);

  // Write-through cache hits update the cached copy and queue the bus
  // write; misses do not allocate and are visible after a later linefill.
  cp15.writeRegister(0, 3, 0, 0, 0u); // Cd=1, Bd=0: write-through
  memory.write32(ram + 0x200u, 0x0BADF00Du);
  assert(memory.read32(ram + 0x200u) == 0x0BADF00Du);
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x200u) == 0xCAFEBABEu);
  cp15.writeRegister(0, 7, 10, 4, 0u);
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x200u) == 0x0BADF00Du);
  memory.write32(ram + 0x240u, 0x10203040u); // write miss: no allocation
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x240u) != 0x10203040u);
  assert(memory.read32(ram + 0x240u) == 0x10203040u); // linefill drains
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x240u) == 0x10203040u);
  cp15.writeRegister(0, 3, 0, 0, 1u); // restore write-back mode

  // Write-through, non-bufferable cache hits must reach the bus immediately.
  cp15.writeRegister(0, 3, 0, 0, 0u); // disable bufferability
  memory.write32(ram + 0x200u, 0xA1B2C3D4u);
  assert(memory.read32(ram + 0x200u) == 0xA1B2C3D4u);
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x200u) == 0xA1B2C3D4u);
  cp15.writeRegister(0, 3, 0, 0, 1u); // restore bufferable write-through

  // Cache lockdown pins a selected segment against replacement. Fill
  // segment zero, lock it, then churn four addresses mapping to the same set.
  constexpr uint32_t lockedAddress = ram + 0x800u;
  bus.write32(NDSBus::Cpu::Arm9, lockedAddress, 0x11112222u);
  cp15.writeRegister(0, 9, 0, 0, 0x80000000u); // DL=1, Dindex=0
  assert(memory.read32(lockedAddress) == 0x11112222u);
  cp15.writeRegister(0, 9, 0, 0, 1u); // DL=0, segment zero locked
  bus.write32(NDSBus::Cpu::Arm9, lockedAddress, 0x33334444u);
  for (unsigned i = 1; i <= 4; ++i) {
    const uint32_t conflict = lockedAddress + i * 0x400u;
    bus.write32(NDSBus::Cpu::Arm9, conflict, 0xA0000000u | i);
    assert(memory.read32(conflict) == (0xA0000000u | i));
  }
  assert(memory.read32(lockedAddress) == 0x11112222u);
  cp15.writeRegister(0, 7, 6, 0, 0u); // flush D-cache before disabling it
  cp15.writeRegister(0, 7, 10, 4, 0u);

  // Instruction-cache lockdown independently pins an I-cache segment.
  constexpr uint32_t lockedCode = ram + 0x1000u;
  bus.write32(NDSBus::Cpu::Arm9, lockedCode, 0xE3A00031u);
  cp15.writeRegister(0, 9, 0, 1, 0x80000000u); // IL=1, Iindex=0
  assert(memory.fetch32(lockedCode) == 0xE3A00031u);
  cp15.writeRegister(0, 9, 0, 1, 1u); // IL=0, segment zero locked
  bus.write32(NDSBus::Cpu::Arm9, lockedCode, 0xE3A00032u);
  for (unsigned i = 1; i <= 4; ++i) {
    const uint32_t conflict = lockedCode + i * 0x800u;
    bus.write32(NDSBus::Cpu::Arm9, conflict, 0xE3A00040u + i);
    assert(memory.fetch32(conflict) == 0xE3A00040u + i);
  }
  assert(memory.fetch32(lockedCode) == 0xE3A00031u);
  cp15.writeRegister(0, 7, 5, 0, 0u); // flush I-cache

  // Non-cacheable, bufferable stores are queued and become visible on drain.
  cp15.writeRegister(0, 2, 0, 0, 0u); // disable D-cacheability for area 0
  memory.write32(ram + 0x300u, 0x13579BDFu);
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x300u) != 0x13579BDFu);
  cp15.writeRegister(0, 7, 10, 4, 0u);
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x300u) == 0x13579BDFu);

  // Round-robin replacement is selected by CP15 control bit 14. Four
  // colliding fills occupy the four ways; the fifth replaces way zero.
  cp15.writeRegister(0, 9, 0, 0, 0u); // unlock D-cache
  cp15.writeRegister(0, 2, 0, 0, 1u); // cacheable area 0
  cp15.writeRegister(0, 3, 0, 0, 1u); // write-back
  cp15.writeRegister(0, 1, 0, 0, cp15.control() | (1u << 14u));
  const uint32_t replacementBase = ram + 0x1000u;
  for (unsigned way = 0; way < 4u; ++way)
    (void)memory.read32(replacementBase + way * 0x400u);
  bus.write32(NDSBus::Cpu::Arm9, replacementBase, 0x13579BDFu);
  (void)memory.read32(replacementBase + 4u * 0x400u);
  assert(memory.read32(replacementBase) == 0x13579BDFu);

  // The 16-entry hardware FIFO holds eight address/data transfer pairs.
  // The ninth queued word forces an ordered drain of the first eight.
  cp15.writeRegister(0, 2, 0, 0, 0u); // non-cacheable area 0
  for (unsigned i = 0; i < 8u; ++i)
    memory.write32(ram + 0x400u + i * 4u, 0xB0000000u | i);
  for (unsigned i = 0; i < 8u; ++i)
    assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x400u + i * 4u) == 0u);
  memory.write32(ram + 0x420u, 0xB0000008u);
  for (unsigned i = 0; i < 8u; ++i)
    assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x400u + i * 4u) ==
           (0xB0000000u | i));
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x420u) == 0u);
  cp15.writeRegister(0, 7, 10, 4, 0u);
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x420u) == 0xB0000008u);

  // A bufferable read drains earlier writes before returning external data.
  memory.write32(ram + 0x304u, 0x2468ACE0u);
  assert(memory.read32(ram + 0x304u) == 0x2468ACE0u);
  assert(bus.read32(NDSBus::Cpu::Arm9, ram + 0x304u) == 0x2468ACE0u);

  // Give the DTCM address an MPU region, then verify instruction fetches
  // still use the ordinary external bus rather than the data TCM overlay.
  cp15.writeRegister(0, 6, 2, 0, 0x027C0000u | (13u << 1u) | 1u);
  cp15.writeRegister(0, 5, 0, 2, 0x00000330u); // region 2 AP=11
  cp15.writeRegister(0, 5, 0, 3, 0x00000330u);
  assert(memory.fetch32(0x027C0000u) ==
         bus.read32(NDSBus::Cpu::Arm9, 0x027C0000u));

  // Reset disables and invalidates the caches and discards dirty cache state.
  cp15.writeRegister(0, 2, 0, 0, 1u);
  cp15.writeRegister(0, 3, 0, 0, 1u);
  const uint32_t resetAddress = ram + 0x2000u;
  (void)memory.read32(resetAddress);
  memory.write32(resetAddress, 0xFACEB00Cu);
  assert(bus.read32(NDSBus::Cpu::Arm9, resetAddress) != 0xFACEB00Cu);
  cp15.reset();
  assert(bus.read32(NDSBus::Cpu::Arm9, resetAddress) != 0xFACEB00Cu);
  assert(memory.read32(resetAddress) != 0xFACEB00Cu);
}

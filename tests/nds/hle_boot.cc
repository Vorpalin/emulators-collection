#include <cassert>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "emulators/console/nds/NDSConsole.hh"

namespace {

void put(std::vector<uint8_t>& rom, std::size_t offset, uint32_t value) {
  for (unsigned i = 0; i < 4u; ++i)
    rom[offset + i] = static_cast<uint8_t>(value >> (i * 8u));
}

void code(std::vector<uint8_t>& rom, std::size_t offset,
          std::initializer_list<uint32_t> words) {
  for (const uint32_t word : words) {
    put(rom, offset, word);
    offset += 4u;
  }
}

}  // namespace

int main() {
  std::vector<uint8_t> rom(0x800u, 0);
  put(rom, 0x20u, 0x200u);
  put(rom, 0x24u, 0x02000000u);
  put(rom, 0x28u, 0x02000000u);
  put(rom, 0x2Cu, 0x100u);
  put(rom, 0x30u, 0x400u);
  put(rom, 0x34u, 0x02100000u);
  put(rom, 0x38u, 0x02100000u);
  put(rom, 0x3Cu, 0x10u);
  code(rom, 0x200u,
       {
           0xE3A00405u,  // mov r0, #0x05000000
           0xE3A0101Fu,  // mov r1, #31
           0xE1C010B0u,  // strh r1, [r0]      red backdrop
           0xE3A02090u,  // mov r2, #0x90      immediate with bits 4 and 7
           0xE3A00064u,  // mov r0, #100
           0xE3A01007u,  // mov r1, #7
           0xEF060000u,  // swi Div
           0xE3A04402u,  // mov r4, #0x02000000
           0xE5840300u,  // str r0, [r4, #0x300]
           0xE5842304u,  // str r2, [r4, #0x304]
           0xEF020000u,  // swi Halt
           0xEAFFFFFEu,  // b .
       });
  code(rom, 0x400u, {0xEAFFFFFEu});

  NDSConsole console;
  assert(console.loadProgram(rom.data(), rom.size()));
  console.stepFrame();
  NDSBus& bus = console.bus();
  constexpr auto kArm9 = NDSBus::Cpu::Arm9;
  assert(bus.read16(kArm9, 0x05000000u) == 0x001Fu);
  assert(bus.read32(kArm9, 0x02000300u) == 14u);
  assert(bus.read32(kArm9, 0x02000304u) == 0x90u);
  assert(bus.read32(kArm9, 0x027FFE20u) == 0x200u);
  const auto report = console.report(kArm9);
  assert(report.undefinedCount == 0u && report.halted);
  assert(report.biosCalls[0x06] == 1u && report.biosCalls[0x02] == 1u);
  return 0;
}

#include "emulators/cpu/nds_cp15/NDSCP15.hh"

#include <cassert>
#include <cstdint>

int main() {
  NDSCP15 cp15;
  assert(cp15.readRegister(0, 0, 0, 0) == 0x41059461u);
  assert(cp15.readRegister(0, 0, 0, 1) == 0x0F0D2112u);
  assert(cp15.readRegister(0, 0, 0, 2) == ((5u << 18u) | (6u << 6u)));
  assert(cp15.readRegister(0, 1, 0, 0) == 0u);

  // MRC p15, 0, r2, c0, c0, 0 reads the ARM946E-S ID register.
  std::array<uint32_t, 16> registers{};
  assert(cp15.executeTransfer(0xEE102F10u, registers, true));
  assert(registers[2] == 0x41059461u);
  assert(!cp15.executeTransfer(0xEE102F10u, registers, false));
  assert(!cp15.executeTransfer(0xEE102E10u, registers, true));

  // MRC to r15 transfers only NZCV, not the entire CP15 value or CPSR.
  constexpr uint32_t kSupervisorMode = 0x13u;
  constexpr uint32_t kIrqDisable = 1u << 7u;
  constexpr uint32_t kCarry = 1u << 29u;
  uint32_t cpsr = kSupervisorMode | kIrqDisable | kCarry;
  assert(cp15.executeTransfer(0xEE10FF10u, registers, cpsr, true));
  assert((cpsr & 0xF0000000u) == 0x40000000u);
  assert((cpsr & 0x0FFFFFFFu) ==
         (kSupervisorMode | kIrqDisable | kCarry));
  assert(!cp15.executeTransfer(0xEE01FF10u, registers, cpsr, true));

  // MCR p15, 0, r3, c1, c0, 0 writes the control register.
  registers[3] = NDSCP15::kControlITCMEnable;
  assert(cp15.executeTransfer(0xEE013F10u, registers, true));
  assert(cp15.itcmEnabled());
  cp15.writeRegister(0, 1, 0, 0, 0);
  assert(!cp15.itcmEnabled() && !cp15.dtcmEnabled());

  // Firmware commonly configures ITCM at 0x00000000 / 32 KiB and DTCM at
  // 0x027C0000 / 16 KiB before enabling both through CR1.
  cp15.writeRegister(0, 9, 1, 1, (6u << 1u));
  cp15.writeRegister(0, 9, 1, 0, 0x027C0000u | (5u << 1u));
  cp15.writeRegister(0, 1, 0, 0,
                     NDSCP15::kControlITCMEnable |
                         NDSCP15::kControlDTCMEnable);
  assert(cp15.itcmEnabled() && cp15.dtcmEnabled());
  assert((cp15.control() & 0x78u) == 0x78u);

  uint8_t value = 0;
  assert(cp15.readData8(0x00000000u, value) && value == 0u);
  assert(cp15.writeData8(0x00000000u, 0xA5u));
  assert(cp15.readInstruction8(0x00000000u, value) && value == 0xA5u);
  assert(cp15.readInstruction8(0x00007FFFu, value));
  assert(!cp15.readInstruction8(0x00008000u, value));

  assert(cp15.writeData8(0x027C0000u, 0x5Au));
  assert(cp15.readData8(0x027C0000u, value) && value == 0x5Au);
  assert(cp15.writeData8(0x027C3FFFu, 0xC3u));
  assert(cp15.readData8(0x027C3FFFu, value) && value == 0xC3u);
  assert(!cp15.readData8(0x027C4000u, value));

  // ITCM region descriptors may advertise a larger mirror than physical
  // storage; the physical 32 KiB RAM is mirrored in the configured overlay.
  cp15.writeRegister(0, 9, 1, 1, (0x10u << 1u));
  assert(cp15.writeData8(0x00010000u, 0x77u));
  assert(cp15.readInstruction8(0x00010000u, value) && value == 0x77u);

  // The largest legal region encoding must not overflow a 32-bit shift.
  cp15.writeRegister(0, 9, 1, 1, (0x1Fu << 1u));
  assert(cp15.readInstruction8(0xFFFF'FFFFu, value));

  cp15.reset();
  assert(!cp15.itcmEnabled() && !cp15.dtcmEnabled());
  assert(!cp15.readData8(0x027C0000u, value));
}

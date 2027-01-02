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
         (kSupervisorMode | kIrqDisable));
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

  // TCM load mode redirects reads to external memory/cache while writes
  // continue to populate the selected TCM for firmware image initialization.
  cp15.writeRegister(0, 1, 0, 0,
                     NDSCP15::kControlITCMEnable | (1u << 19u));
  assert(!cp15.readInstruction8(0x00000000u, value));
  assert(!cp15.readData8(0x00000000u, value));
  assert(cp15.writeData8(0x00000000u, 0x3Cu));
  cp15.writeRegister(0, 1, 0, 0, NDSCP15::kControlITCMEnable);
  assert(cp15.readInstruction8(0x00000000u, value) && value == 0x3Cu);

  cp15.writeRegister(0, 1, 0, 0,
                     NDSCP15::kControlDTCMEnable | (1u << 17u));
  assert(!cp15.readData8(0x027C0000u, value));
  assert(cp15.writeData8(0x027C0000u, 0x69u));
  cp15.writeRegister(0, 1, 0, 0, NDSCP15::kControlDTCMEnable);
  assert(cp15.readData8(0x027C0000u, value) && value == 0x69u);

  // The largest legal region encoding must not overflow a 32-bit shift.
  cp15.writeRegister(0, 9, 1, 1, (0x1Fu << 1u));
  cp15.writeRegister(0, 1, 0, 0, NDSCP15::kControlITCMEnable);
  assert(cp15.readInstruction8(0xFFFF'FFFFu, value));

  // ARM946E-S MPU: region 0 covers 4 KiB at 0x02000000. AP=01
  // grants privileged read/write only; AP=10 adds user read-only access.
  cp15.reset();
  cp15.writeRegister(0, 6, 0, 0, 0x02000000u | (0x0Bu << 1u) | 1u);
  cp15.writeRegister(0, 5, 0, 2, 0x1u); // data region 0: AP=01
  cp15.writeRegister(0, 5, 0, 3, 0x1u); // instruction region 0: AP=01
  cp15.writeRegister(0, 1, 0, 0, 1u);   // enable MPU
  assert(cp15.checkAccess(0x02000000u, false, false, true));
  assert(cp15.checkAccess(0x02000FFFu, true, false, true));
  assert(!cp15.checkAccess(0x02000000u, false, false, false));
  assert(!cp15.checkAccess(0x02000000u, false, true, false));
  assert(!cp15.checkAccess(0x02001000u, false, false, true));

  // AP=10 permits unprivileged reads but rejects unprivileged writes.
  cp15.writeRegister(0, 5, 0, 2, 0x2u);
  cp15.writeRegister(0, 5, 0, 3, 0x2u);
  assert(cp15.checkAccess(0x02000000u, false, false, false));
  assert(!cp15.checkAccess(0x02000000u, true, false, false));
  assert(cp15.checkAccess(0x02000000u, false, true, false));

  // Region 7 has priority over region 0 when their address ranges overlap.
  cp15.writeRegister(0, 6, 7, 0, 0x02000000u | (0x0Bu << 1u) | 1u);
  cp15.writeRegister(0, 5, 0, 2, 0x00000002u); // region 0 AP=10
  // Region 7 AP=00 denies access despite the permissive lower region.
  assert(!cp15.checkAccess(0x02000000u, false, false, true));

  // ARM946E-S cacheability and bufferability are independently selected
  // by address area (A[31:29]), gated by MPU and cache enable controls.
  cp15.reset();
  cp15.writeRegister(0, 2, 0, 0, 1u << 1u); // D-cacheable area 1
  cp15.writeRegister(0, 2, 0, 1, 1u << 1u); // I-cacheable area 1
  cp15.writeRegister(0, 3, 0, 0, 1u << 1u); // bufferable area 1
  assert(!cp15.dataCacheable(0x20000000u));
  assert(!cp15.instructionCacheable(0x20000000u));
  assert(!cp15.bufferable(0x20000000u)); // MPU disabled
  cp15.writeRegister(0, 1, 0, 0, 1u | (1u << 2u) | (1u << 12u));
  assert(cp15.dataCacheable(0x20000000u));
  assert(cp15.instructionCacheable(0x20000000u));
  assert(cp15.bufferable(0x20000000u));
  assert(!cp15.dataCacheable(0x40000000u));
  assert(cp15.readRegister(0, 2, 0, 0) == (1u << 1u));
  assert(cp15.readRegister(0, 2, 0, 1) == (1u << 1u));
  assert(cp15.readRegister(0, 3, 0, 0) == (1u << 1u));

  unsigned drains = 0;
  unsigned maintenance = 0;
  cp15.setWriteBufferDrain([&] { ++drains; });
  cp15.setCacheMaintenance([&](uint8_t, uint8_t, uint32_t) { ++maintenance; });
  cp15.writeRegister(0, 7, 10, 4, 0u); // drain write buffer
  cp15.writeRegister(0, 7, 5, 0, 0u);  // flush I-cache
  cp15.writeRegister(0, 7, 6, 1, 0x20000020u); // flush D-cache line
  assert(drains == 1u && maintenance == 2u);
  unsigned waitRequests = 0;
  cp15.setWaitForInterrupt([&] { ++waitRequests; });
  cp15.writeRegister(0, 7, 0, 4, 0u); // WFI
  assert(waitRequests == 1u && drains == 2u);
  cp15.writeRegister(0, 15, 8, 2, 0u); // legacy ARM946E-S WFI
  assert(waitRequests == 2u && drains == 3u);
  cp15.setWaitForInterrupt({});

  cp15.writeRegister(0, 7, 10, 2, 0xC0000020u); // clean by index/segment
  cp15.writeRegister(0, 7, 14, 2, 0x80000020u); // clean+flush by index
  assert(maintenance == 4u);

  cp15.writeRegister(0, 9, 0, 0, 0xFFFFFFFFu);
  cp15.writeRegister(0, 9, 0, 1, 0xA5A5A5A5u);
  assert(cp15.readRegister(0, 9, 0, 0) == 0x80000003u);
  assert(cp15.readRegister(0, 9, 0, 1) == 0x80000001u);

  cp15.writeRegister(0, 1, 0, 0, 1u << 14u);
  assert(cp15.roundRobinReplacement());
  cp15.reset();
  assert(!cp15.roundRobinReplacement());
  assert(!cp15.itcmEnabled() && !cp15.dtcmEnabled());
  assert(!cp15.readData8(0x027C0000u, value));
}

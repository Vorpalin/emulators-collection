#include "emulators/cpu/nds_cp15/NDSCP15.hh"

#include <algorithm>

NDSCP15::NDSCP15() { reset(); }

void NDSCP15::reset() {
  control_ = 0;
  // ARM946E-S reset configuration: ITCM 32 KiB at zero and DTCM 16 KiB
  // based at 0x027C0000. The region descriptors are configured but disabled.
  itcmRegion_ = (6u << 1u);
  dtcmRegion_ = (5u << 1u);
  itcm_.fill(0);
  dtcm_.fill(0);
}

uint32_t NDSCP15::configuredSize(uint32_t region) {
  const uint32_t encoding = (region >> 1u) & 0x1Fu;
  if (encoding < 3u) return 0;
  return 4096u << (encoding - 3u);
}

bool NDSCP15::contains(uint32_t address, uint32_t base, uint32_t size) {
  return size != 0 && address >= base &&
         static_cast<uint64_t>(address) <
             static_cast<uint64_t>(base) + size;
}

uint32_t NDSCP15::readRegister(uint8_t opcode1, uint8_t crn, uint8_t crm,
                               uint8_t opcode2) const {
  if (opcode1 != 0) return 0;
  if (crn == 0 && crm == 0) {
    if (opcode2 == 0 || (opcode2 >= 3 && opcode2 <= 7))
      return 0x41059461u;  // ARM946E-S, ARMv5TE, revision 1.
    if (opcode2 == 1) return 0x0F0D2112u;  // 4 KiB D / 8 KiB I cache.
    if (opcode2 == 2)
      return (5u << 18u) | (6u << 6u);  // 16 KiB DTCM, 32 KiB ITCM.
  }
  if (crn == 1 && crm == 0 && opcode2 == 0) return control_;
  if (crn == 9 && crm == 1) {
    if (opcode2 == 0) return dtcmRegion_;
    if (opcode2 == 1) return itcmRegion_;
  }
  return 0;
}

void NDSCP15::writeRegister(uint8_t opcode1, uint8_t crn, uint8_t crm,
                            uint8_t opcode2, uint32_t value) {
  if (opcode1 != 0) return;
  if (crn == 1 && crm == 0 && opcode2 == 0) {
    // Preserve only modeled ARM946 control bits. The DS runs little-endian;
    // MMU/cache/protection controls are retained as state but not implemented.
    constexpr uint32_t modeledMask =
        (1u << 0u) | (1u << 2u) | (0xFu << 3u) | (1u << 12u) |
        (1u << 13u) | (1u << 14u) | (1u << 15u) |
        kControlDTCMEnable | (1u << 17u) | kControlITCMEnable |
        (1u << 19u) | (1u << 22u);
    // Reserved SBO bits 6:3 read as one; the DS is always little-endian.
    control_ = (value & modeledMask & ~(1u << 7u)) | (0xFu << 3u);
    return;
  }
  if (crn == 9 && crm == 1) {
    if (opcode2 == 0) dtcmRegion_ = value & 0xFFFFF03Eu;
    if (opcode2 == 1) itcmRegion_ = value & 0x0000003Eu;
  }
}

bool NDSCP15::readInstruction8(uint32_t address, uint8_t& value) const {
  if (!itcmEnabled()) return false;
  const uint32_t size = configuredSize(itcmRegion_);
  if (!contains(address, 0, size)) return false;
  value = itcm_[address % itcm_.size()];
  return true;
}

bool NDSCP15::readData8(uint32_t address, uint8_t& value) const {
  // The ARM946E-S gives ITCM priority when the two visible regions overlap.
  if (itcmEnabled()) {
    const uint32_t size = configuredSize(itcmRegion_);
    if (contains(address, 0, size)) {
      value = itcm_[address % itcm_.size()];
      return true;
    }
  }
  if (dtcmEnabled()) {
    const uint32_t size = configuredSize(dtcmRegion_);
    const uint32_t base = dtcmRegion_ & 0xFFFFF000u;
    if (contains(address, base, size)) {
      value = dtcm_[(address - base) % dtcm_.size()];
      return true;
    }
  }
  return false;
}

bool NDSCP15::writeData8(uint32_t address, uint8_t value) {
  if (itcmEnabled()) {
    const uint32_t size = configuredSize(itcmRegion_);
    if (contains(address, 0, size)) {
      itcm_[address % itcm_.size()] = value;
      return true;
    }
  }
  if (dtcmEnabled()) {
    const uint32_t size = configuredSize(dtcmRegion_);
    const uint32_t base = dtcmRegion_ & 0xFFFFF000u;
    if (contains(address, base, size)) {
      dtcm_[(address - base) % dtcm_.size()] = value;
      return true;
    }
  }
  return false;
}

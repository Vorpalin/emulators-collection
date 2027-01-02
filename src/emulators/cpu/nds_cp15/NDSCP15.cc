#include "emulators/cpu/nds_cp15/NDSCP15.hh"

#include <algorithm>

NDSCP15::NDSCP15() { reset(); }

void NDSCP15::reset() {
  control_ = 0;
  dataCacheConfiguration_ = 0;
  instructionCacheConfiguration_ = 0;
  writeBufferConfiguration_ = 0;
  dataLockdown_ = 0;
  instructionLockdown_ = 0;
  // ARM946E-S reset descriptors encode 32 KiB ITCM and 16 KiB DTCM.
  // Both region bases reset to zero; firmware programs the DTCM base.
  // The descriptors are configured but disabled by the reset control value.
  itcmRegion_ = (6u << 1u);
  dtcmRegion_ = (5u << 1u);
  itcm_.fill(0);
  dtcm_.fill(0);
  dataAccessPermissions_ = 0;
  instructionAccessPermissions_ = 0;
  protectionRegions_.fill(0);
  if (resetMemoryState_) resetMemoryState_();
}

uint64_t NDSCP15::configuredSize(uint32_t region) {
  const uint32_t encoding = (region >> 1u) & 0x1Fu;
  if (encoding < 3u) return 0;
  // Use 64-bit arithmetic: large, guest-programmed region encodings can
  // otherwise overflow a 32-bit left shift before the range check.
  return uint64_t{4096} << (encoding - 3u);
}

bool NDSCP15::contains(uint32_t address, uint32_t base, uint64_t size) {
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
  if (crn == 2 && crm == 0 && opcode2 == 0) return dataCacheConfiguration_;
  if (crn == 2 && crm == 0 && opcode2 == 1) return instructionCacheConfiguration_;
  if (crn == 3 && crm == 0 && opcode2 == 0) return writeBufferConfiguration_;
  if (crn == 9 && crm == 0 && opcode2 == 0) return dataLockdown_;
  if (crn == 9 && crm == 0 && opcode2 == 1) return instructionLockdown_;
  if (crn == 5 && crm == 0 && opcode2 == 0) {
    uint32_t standard = 0;
    for (unsigned region = 0; region < 8; ++region)
      standard |= ((dataAccessPermissions_ >> (region * 4u)) & 3u)
                  << (region * 2u);
    return standard;
  }
  if (crn == 5 && crm == 0 && opcode2 == 1) {
    uint32_t standard = 0;
    for (unsigned region = 0; region < 8; ++region)
      standard |= ((instructionAccessPermissions_ >> (region * 4u)) & 3u)
                  << (region * 2u);
    return standard;
  }
  if (crn == 5 && crm == 0 && opcode2 == 2)
    return dataAccessPermissions_;
  if (crn == 5 && crm == 0 && opcode2 == 3)
    return instructionAccessPermissions_;
  if (crn == 6 && opcode2 <= 1 && crm < protectionRegions_.size())
    return protectionRegions_[crm];
  if (crn == 9 && crm == 1) {
    if (opcode2 == 0) return dtcmRegion_;
    if (opcode2 == 1) return itcmRegion_;
  }
  return 0;
}

bool NDSCP15::executeTransfer(uint32_t instruction,
                                 std::array<uint32_t, 16>& registers,
                                 bool privileged) {
  constexpr uint32_t kTransferPatternMask = 0x0F000010u;
  constexpr uint32_t kTransferPattern = 0x0E000010u;
  constexpr uint32_t kCoprocessorMask = 0x00000F00u;
  constexpr uint32_t kCp15 = 0x00000F00u;
  if ((instruction & kTransferPatternMask) != kTransferPattern ||
      (instruction & kCoprocessorMask) != kCp15 || !privileged)
    return false;

  const uint8_t opcode1 = static_cast<uint8_t>((instruction >> 21u) & 0x7u);
  const bool read = (instruction & (1u << 20u)) != 0;
  const uint8_t crn = static_cast<uint8_t>((instruction >> 16u) & 0xFu);
  const uint8_t rd = static_cast<uint8_t>((instruction >> 12u) & 0xFu);
  const uint8_t opcode2 = static_cast<uint8_t>((instruction >> 5u) & 0x7u);
  const uint8_t crm = static_cast<uint8_t>(instruction & 0xFu);
  if (rd == 15u) return false;

  if (read) {
    registers[rd] = readRegister(opcode1, crn, crm, opcode2);
  } else {
    writeRegister(opcode1, crn, crm, opcode2, registers[rd]);
  }
  return true;
}


bool NDSCP15::executeTransfer(uint32_t instruction,
                              std::array<uint32_t, 16>& registers,
                              uint32_t& cpsr, bool privileged) {
  constexpr uint32_t kTransferPatternMask = 0x0F000010u;
  constexpr uint32_t kTransferPattern = 0x0E000010u;
  constexpr uint32_t kCoprocessorMask = 0x00000F00u;
  constexpr uint32_t kCp15 = 0x00000F00u;
  if ((instruction & kTransferPatternMask) != kTransferPattern ||
      (instruction & kCoprocessorMask) != kCp15 || !privileged)
    return false;

  const uint8_t opcode1 = static_cast<uint8_t>((instruction >> 21u) & 0x7u);
  const bool read = (instruction & (1u << 20u)) != 0;
  const uint8_t crn = static_cast<uint8_t>((instruction >> 16u) & 0xFu);
  const uint8_t rd = static_cast<uint8_t>((instruction >> 12u) & 0xFu);
  const uint8_t opcode2 = static_cast<uint8_t>((instruction >> 5u) & 0x7u);
  const uint8_t crm = static_cast<uint8_t>(instruction & 0xFu);

  // MCR from r15 is architecturally unpredictable. MRC to r15 transfers
  // only the top four bits into CPSR.NZCV, leaving control bits untouched.
  if (!read && rd == 15u) return false;
  if (read) {
    const uint32_t value = readRegister(opcode1, crn, crm, opcode2);
    if (rd == 15u) {
      constexpr uint32_t kNzcvMask = 0xF0000000u;
      cpsr = (cpsr & ~kNzcvMask) | (value & kNzcvMask);
    } else {
      registers[rd] = value;
    }
  } else {
    writeRegister(opcode1, crn, crm, opcode2, registers[rd]);
  }
  return true;
}

void NDSCP15::writeRegister(uint8_t opcode1, uint8_t crn, uint8_t crm,
                            uint8_t opcode2, uint32_t value) {
  if (opcode1 != 0) return;
  if (crn == 1 && crm == 0 && opcode2 == 0) {
    // Preserve only modeled ARM946 control bits. The DS runs little-endian;
    // MPU and cache control bits are retained; MPU regions are modeled below.
    constexpr uint32_t modeledMask =
        (1u << 0u) | (1u << 2u) | (0xFu << 3u) | (1u << 12u) |
        (1u << 13u) | (1u << 14u) | (1u << 15u) |
        kControlDTCMEnable | (1u << 17u) | kControlITCMEnable |
        (1u << 19u) | (1u << 22u);
    // Reserved SBO bits 6:3 read as one; the DS is always little-endian.
    control_ = (value & modeledMask & ~(1u << 7u)) | (0xFu << 3u);
    return;
  }
  if (crn == 2 && crm == 0) {
    if (opcode2 == 0) dataCacheConfiguration_ = value & 0xFFu;
    if (opcode2 == 1) instructionCacheConfiguration_ = value & 0xFFu;
    return;
  }
  if (crn == 3 && crm == 0 && opcode2 == 0) {
    writeBufferConfiguration_ = value & 0xFFu;
    return;
  }
  if (crn == 9 && crm == 0) {
    if (opcode2 == 0) dataLockdown_ = value & 0x80000003u;
    if (opcode2 == 1) instructionLockdown_ = value & 0x80000003u;
    return;
  }
  if (crn == 7 && crm == 0 && opcode2 == 4) {
    if (drainWriteBuffer_) drainWriteBuffer_();
    if (waitForInterrupt_) waitForInterrupt_();
    return;
  }
  // ARM946E-S Rev 1 also accepts the legacy c15,c8,2 WFI encoding.
  if (crn == 15 && crm == 8 && opcode2 == 2) {
    if (drainWriteBuffer_) drainWriteBuffer_();
    if (waitForInterrupt_) waitForInterrupt_();
    return;
  }
  if (crn == 7) {
    // c7,c10,4 drains the 16-entry write buffer; other supported operations
    // are forwarded to the memory-side cache model.
    if (opcode2 == 4 && crm == 10) {
      if (drainWriteBuffer_) drainWriteBuffer_();
      return;
    }
    const bool supported =
        (crm == 5 && (opcode2 == 0 || opcode2 == 1)) ||
        (crm == 6 && (opcode2 == 0 || opcode2 == 1)) ||
        (crm == 13 && opcode2 == 1) ||
        (crm == 10 && (opcode2 == 1 || opcode2 == 2)) ||
        (crm == 14 && (opcode2 == 1 || opcode2 == 2));
    if (supported && cacheMaintenance_)
      cacheMaintenance_(crm, opcode2, value);
    return;
  }
  if (crn == 5 && crm == 0) {
    if (opcode2 == 0 || opcode2 == 1) {
      uint32_t extended = 0;
      for (unsigned region = 0; region < 8; ++region) {
        const uint32_t permission = (value >> (region * 2u)) & 3u;
        extended |= permission << (region * 4u);
      }
      if (opcode2 == 0) dataAccessPermissions_ = extended;
      else instructionAccessPermissions_ = extended;
    } else if (opcode2 == 2) {
      dataAccessPermissions_ = value;
    } else if (opcode2 == 3) {
      instructionAccessPermissions_ = value;
    }
    return;
  }
  if (crn == 6 && opcode2 == 0 && crm < protectionRegions_.size()) {
    protectionRegions_[crm] = value & 0xFFFFF03Fu;
    return;
  }
  if (crn == 9 && crm == 1) {
    if (opcode2 == 0) dtcmRegion_ = value & 0xFFFFF03Eu;
    if (opcode2 == 1) itcmRegion_ = value & 0x0000003Eu;
  }
}

bool NDSCP15::checkAccess(uint32_t address, bool write,
                           bool instruction, bool privileged) const {
  // With the MPU disabled, the ARM946E-S imposes no region permissions.
  if ((control_ & 1u) == 0u) return true;

  const uint32_t permissions =
      instruction ? instructionAccessPermissions_ : dataAccessPermissions_;
  // Region 7 has the highest priority when regions overlap.
  for (int region = 7; region >= 0; --region) {
    const uint32_t descriptor = protectionRegions_[static_cast<unsigned>(region)];
    if ((descriptor & 1u) == 0u) continue;
    const unsigned sizeEncoding = (descriptor >> 1u) & 0x1Fu;
    if (sizeEncoding < 11u) continue;  // Reserved encodings never match.
    const uint64_t size = uint64_t{4096} << (sizeEncoding - 11u);
    const uint32_t base = descriptor & 0xFFFFF000u;
    if (!contains(address, base, size)) continue;

    const unsigned access =
        (permissions >> (static_cast<unsigned>(region) * 4u)) & 0xFu;
    // Standard encodings 0-3 and extended read-only encodings 5-6.
    if (access == 0u || access == 4u || access == 7u ||
        access >= 8u)
      return false;
    if (privileged)
      return access <= 3u || (!write && (access == 5u || access == 6u));
    if (write) return access == 3u;
    return access == 2u || access == 3u || access == 6u;
  }
  // An enabled MPU denies addresses that do not belong to an enabled region.
  return false;
}

bool NDSCP15::readInstruction8(uint32_t address, uint8_t& value) const {
  if (!itcmEnabled() || itcmLoadMode()) return false;
  const uint64_t size = configuredSize(itcmRegion_);
  if (!contains(address, 0, size)) return false;
  value = itcm_[address % itcm_.size()];
  return true;
}

bool NDSCP15::readData8(uint32_t address, uint8_t& value) const {
  // The ARM946E-S gives ITCM priority when the two visible regions overlap.
  if (itcmEnabled() && !itcmLoadMode()) {
    const uint64_t size = configuredSize(itcmRegion_);
    if (contains(address, 0, size)) {
      value = itcm_[address % itcm_.size()];
      return true;
    }
  }
  if (dtcmEnabled() && !dtcmLoadMode()) {
    const uint64_t size = configuredSize(dtcmRegion_);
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
    const uint64_t size = configuredSize(itcmRegion_);
    if (contains(address, 0, size)) {
      itcm_[address % itcm_.size()] = value;
      return true;
    }
  }
  if (dtcmEnabled()) {
    const uint64_t size = configuredSize(dtcmRegion_);
    const uint32_t base = dtcmRegion_ & 0xFFFFF000u;
    if (contains(address, base, size)) {
      dtcm_[(address - base) % dtcm_.size()] = value;
      return true;
    }
  }
  return false;
}


bool NDSCP15::dataCacheable(uint32_t address) const {
  if ((control_ & 1u) == 0u || (control_ & (1u << 2u)) == 0u) return false;
  return (dataCacheConfiguration_ & (1u << (address >> 29u))) != 0u;
}

bool NDSCP15::instructionCacheable(uint32_t address) const {
  if ((control_ & 1u) == 0u || (control_ & (1u << 12u)) == 0u) return false;
  return (instructionCacheConfiguration_ & (1u << (address >> 29u))) != 0u;
}

bool NDSCP15::bufferable(uint32_t address) const {
  if ((control_ & 1u) == 0u) return false;
  return (writeBufferConfiguration_ & (1u << (address >> 29u))) != 0u;
}

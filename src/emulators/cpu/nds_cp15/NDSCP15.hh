#pragma once

#include <array>
#include <cstdint>

/// ARM946E-S CP15 control subset and physical tightly-coupled memories.
///
/// This models the DS ARM9's fixed 32 KiB ITCM and 16 KiB DTCM storage,
/// CP15 control/region registers, and the address overlays used by data and
/// instruction accesses. Cache and protection-unit operations are not modeled.
class NDSCP15 {
 public:
  static constexpr uint32_t kControlDTCMEnable = 1u << 16;
  static constexpr uint32_t kControlITCMEnable = 1u << 18;
  static constexpr uint32_t kITCMPhysicalSize = 32u * 1024u;
  static constexpr uint32_t kDTCMPhysicalSize = 16u * 1024u;

  NDSCP15();
  void reset();

  uint32_t readRegister(uint8_t opcode1, uint8_t crn, uint8_t crm,
                        uint8_t opcode2) const;
  void writeRegister(uint8_t opcode1, uint8_t crn, uint8_t crm,
                     uint8_t opcode2, uint32_t value);

  /// Execute an ARM MRC/MCR p15 instruction without a CPSR reference.
  /// Returns false for non-CP15 encodings, unprivileged access, or Rd=15.
  bool executeTransfer(uint32_t instruction,
                       std::array<uint32_t, 16>& registers,
                       bool privileged);

  /// Variant for a CPU integration that supplies CPSR. MRC with Rd=15
  /// updates only CPSR.NZCV from the value returned by CP15.
  bool executeTransfer(uint32_t instruction,
                       std::array<uint32_t, 16>& registers,
                       uint32_t& cpsr, bool privileged);

  bool readInstruction8(uint32_t address, uint8_t& value) const;
  bool readData8(uint32_t address, uint8_t& value) const;
  bool writeData8(uint32_t address, uint8_t value);
  /// Check ARM946E-S MPU permissions. Instruction fetches are read accesses.
  bool checkAccess(uint32_t address, bool write, bool instruction,
                   bool privileged) const;

  uint32_t control() const { return control_; }
  uint32_t itcmRegion() const { return itcmRegion_; }
  uint32_t dtcmRegion() const { return dtcmRegion_; }
  bool itcmEnabled() const { return (control_ & kControlITCMEnable) != 0; }
  bool dtcmEnabled() const { return (control_ & kControlDTCMEnable) != 0; }

 private:
  uint32_t control_ = 0;
  uint32_t itcmRegion_ = 0;
  uint32_t dtcmRegion_ = 0;
  uint32_t dataAccessPermissions_ = 0xFFFFFFFFu;
  uint32_t instructionAccessPermissions_ = 0xFFFFFFFFu;
  std::array<uint32_t, 8> protectionRegions_{};
  std::array<uint8_t, kITCMPhysicalSize> itcm_{};
  std::array<uint8_t, kDTCMPhysicalSize> dtcm_{};

  static uint64_t configuredSize(uint32_t region);
  static bool contains(uint32_t address, uint32_t base, uint64_t size);
};

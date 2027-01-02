#pragma once

#include "emulators/bus/nds_bus/NDSBus.hh"
#include "emulators/cpu/nds_cp15/NDSCP15.hh"

#include <cstdint>
#include <stdexcept>

/// Fault raised when an ARM946E-S memory access violates the MPU.
class NDSARM9MemoryFault : public std::runtime_error {
 public:
  NDSARM9MemoryFault(uint32_t address, bool instruction, bool write);
  uint32_t address() const { return address_; }
  bool instructionFetch() const { return instruction_; }
  bool writeAccess() const { return write_; }

 private:
  uint32_t address_;
  bool instruction_;
  bool write_;
};

/// ARM9 memory-access path: CP15 MPU checks and ITCM/DTCM overlays precede
/// the shared DS bus. This is a memory unit, not an instruction core.
class NDSARM9Memory {
 public:
  NDSARM9Memory(NDSBus& bus, NDSCP15& cp15);

  uint8_t read8(uint32_t address, bool privileged = true) const;
  uint16_t read16(uint32_t address, bool privileged = true) const;
  uint32_t read32(uint32_t address, bool privileged = true) const;
  uint32_t fetch32(uint32_t address, bool privileged = true) const;
  void write8(uint32_t address, uint8_t value, bool privileged = true);
  void write16(uint32_t address, uint16_t value, bool privileged = true);
  void write32(uint32_t address, uint32_t value, bool privileged = true);

 private:
  NDSBus& bus_;
  NDSCP15& cp15_;
};

#pragma once

#include "emulators/bus/nds_bus/NDSBus.hh"
#include "emulators/cpu/nds_cp15/NDSCP15.hh"

#include <cstdint>

/// ARM9 memory-access path: CP15 ITCM/DTCM overlays take priority over the
/// shared DS bus. This is a memory unit, not an ARM946E-S instruction core.
class NDSARM9Memory {
 public:
  NDSARM9Memory(NDSBus& bus, NDSCP15& cp15);

  uint8_t read8(uint32_t address) const;
  uint16_t read16(uint32_t address) const;
  uint32_t read32(uint32_t address) const;
  uint32_t fetch32(uint32_t address) const;
  void write8(uint32_t address, uint8_t value);
  void write16(uint32_t address, uint16_t value);
  void write32(uint32_t address, uint32_t value);

 private:
  NDSBus& bus_;
  NDSCP15& cp15_;
};

#include "emulators/bus/nds_arm9_memory/NDSARM9Memory.hh"

NDSARM9Memory::NDSARM9Memory(NDSBus& bus, NDSCP15& cp15)
    : bus_(bus), cp15_(cp15) {}

uint8_t NDSARM9Memory::read8(uint32_t address) const {
  uint8_t value = 0;
  if (cp15_.readData8(address, value)) return value;
  return bus_.read8(NDSBus::Cpu::Arm9, address);
}

uint16_t NDSARM9Memory::read16(uint32_t address) const {
  return static_cast<uint16_t>(read8(address) |
                               (uint16_t{read8(address + 1u)} << 8u));
}

uint32_t NDSARM9Memory::read32(uint32_t address) const {
  return uint32_t{read8(address)} |
         (uint32_t{read8(address + 1u)} << 8u) |
         (uint32_t{read8(address + 2u)} << 16u) |
         (uint32_t{read8(address + 3u)} << 24u);
}

uint32_t NDSARM9Memory::fetch32(uint32_t address) const {
  uint8_t value = 0;
  if (cp15_.readInstruction8(address, value)) {
    const uint32_t b0 = value;
    uint32_t result = b0;
    for (unsigned i = 1; i < 4; ++i) {
      if (cp15_.readInstruction8(address + i, value)) {
        result |= uint32_t{value} << (i * 8u);
      } else {
        result |= uint32_t{bus_.read8(NDSBus::Cpu::Arm9, address + i)}
                  << (i * 8u);
      }
    }
    return result;
  }
  return bus_.read32(NDSBus::Cpu::Arm9, address);
}

void NDSARM9Memory::write8(uint32_t address, uint8_t value) {
  if (!cp15_.writeData8(address, value))
    bus_.write8(NDSBus::Cpu::Arm9, address, value);
}

void NDSARM9Memory::write16(uint32_t address, uint16_t value) {
  write8(address, static_cast<uint8_t>(value));
  write8(address + 1u, static_cast<uint8_t>(value >> 8u));
}

void NDSARM9Memory::write32(uint32_t address, uint32_t value) {
  for (unsigned i = 0; i < 4; ++i)
    write8(address + i, static_cast<uint8_t>(value >> (i * 8u)));
}

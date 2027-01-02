#pragma once

#include "emulators/bus/nds_bus/NDSBus.hh"
#include "emulators/cpu/nds_cp15/NDSCP15.hh"

#include <cstdint>
#include <array>
#include <cstddef>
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

/// ARM9 memory path: MPU checks, ITCM/DTCM, I/D caches and the write buffer
/// precede the shared DS bus. Bus-level burst timing is handled separately.
class NDSARM9Memory {
 public:
  NDSARM9Memory(NDSBus& bus, NDSCP15& cp15);
  ~NDSARM9Memory();
  void reset();
  NDSARM9Memory(const NDSARM9Memory&) = delete;
  NDSARM9Memory& operator=(const NDSARM9Memory&) = delete;

  uint8_t read8(uint32_t address, bool privileged = true) const;
  uint16_t read16(uint32_t address, bool privileged = true) const;
  uint32_t read32(uint32_t address, bool privileged = true) const;
  uint32_t fetch32(uint32_t address, bool privileged = true) const;
  void write8(uint32_t address, uint8_t value, bool privileged = true);
  void write16(uint32_t address, uint16_t value, bool privileged = true);
  void write32(uint32_t address, uint32_t value, bool privileged = true);

 private:
  struct BufferedWrite { uint32_t address; uint32_t value; uint8_t size; };
  struct CacheLine {
    std::array<uint8_t, 32> bytes{};
    uint32_t tag = 0;
    bool valid = false;
    uint8_t dirtyHalves = 0;
  };
  NDSBus& bus_;
  NDSCP15& cp15_;
  // The hardware FIFO has 16 address/data entries; each buffered transfer
  // consumes one address entry and one data entry.
  static constexpr std::size_t kWriteBufferFifoEntries = 16u;
  std::array<BufferedWrite, kWriteBufferFifoEntries / 2u> writeBuffer_{};
  mutable std::array<CacheLine, 128> dataCache_{}; // 4 KiB, 4-way, 32-byte lines
  mutable std::array<CacheLine, 256> instructionCache_{}; // 8 KiB, 4-way
  std::array<uint8_t, 32> dataReplacement_{};
  std::array<uint8_t, 64> instructionReplacement_{};
  uint32_t replacementLfsr_ = 0x1ACEB00Du;
  std::size_t writeBufferSize_ = 0;
  void enqueueWrite(uint32_t address, uint32_t value, uint8_t size);
  void drainWriteBuffer();
  void cacheMaintenance(uint8_t crm, uint8_t opcode2, uint32_t address);
  CacheLine& getCacheLine(CacheLine* cache, std::size_t setCount,
                          uint32_t address, bool instruction, bool privileged) const;
  uint8_t readCachedByte(uint32_t address, bool instruction, bool privileged = true) const;
  void writeCachedByte(uint32_t address, uint8_t value);
  void writeCachedTransfer(uint32_t address, uint32_t value, uint8_t size);
  void writeBack(CacheLine& line, uint32_t lineAddress);
};

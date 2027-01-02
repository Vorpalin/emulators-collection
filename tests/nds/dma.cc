#include "emulators/dma/nds_dma/NDSDMA.hh"
#include "emulators/interrupt_controller/nds_interrupt_controller/NDSInterruptController.hh"

#include <array>
#include <cassert>
#include <cstdint>

int main() {
  using Cpu = NDSInterruptController::Cpu;
  NDSInterruptController interrupts;
  NDSDMA dma(interrupts, Cpu::Arm9);
  std::array<uint32_t, 16> memory{};

  const auto read = [&memory](uint32_t address, bool word) {
    const uint32_t index = (address / (word ? 4u : 2u)) % memory.size();
    return memory[index];
  };
  const auto write = [&memory](uint32_t address, uint32_t value, bool word) {
    const uint32_t index = (address / (word ? 4u : 2u)) % memory.size();
    memory[index] = word ? value : value & 0xFFFFu;
  };

  memory[1] = 0x12345678u;
  memory[2] = 0xAABBCCDDu;
  dma.writeRegister(NDSDMA::kDmaBase + 0u, 4u);
  dma.writeRegister(NDSDMA::kDmaBase + 4u, 40u);
  dma.writeRegister(NDSDMA::kDmaBase + 8u, 2u);
  dma.writeRegister(NDSDMA::kDmaBase + 10u, 0xC400u); // enable + IRQ + 32-bit, immediate
  dma.trigger(0u, read, write);
  assert(memory[10] != 0x12345678u);  // Trigger queues; bus grants execute it.
  assert(dma.service(1u) == 1u);
  assert(memory[10] == 0x12345678u);
  assert(memory[11] != 0xAABBCCDDu);
  assert(dma.service(1u) == 1u);
  assert(memory[11] == 0xAABBCCDDu);
  assert((dma.readControl(0) & 0x8000u) == 0u);
  assert((interrupts.flags(Cpu::Arm9) & (1u << 8u)) != 0u);

  // A timed transfer must wait for its matching start event.
  dma.reset();
  memory[4] = 0xCAFEBABEu;
  dma.writeRegister(NDSDMA::kDmaBase + 0u, 16u);
  dma.writeRegister(NDSDMA::kDmaBase + 4u, 20u);
  dma.writeRegister(NDSDMA::kDmaBase + 8u, 1u);
  dma.writeRegister(NDSDMA::kDmaBase + 10u, 0x9400u); // HBlank, enable, 32-bit
  dma.trigger(0u, read, write);
  assert(dma.service(1u) == 0u);
  assert(memory[5] != 0xCAFEBABEu);
  dma.trigger(2u, read, write);
  assert(dma.service(1u) == 1u);
  assert(memory[5] == 0xCAFEBABEu);

  // Halfword transfer and address decrement.
  dma.reset();
  memory[6] = 0x0000BEEFu;
  dma.writeRegister(NDSDMA::kDmaBase + 0u, 12u);
  dma.writeRegister(NDSDMA::kDmaBase + 4u, 28u);
  dma.writeRegister(NDSDMA::kDmaBase + 8u, 1u);
  dma.writeRegister(NDSDMA::kDmaBase + 10u, 0x8080u); // enable, 16-bit, decrement source
  dma.trigger(0u, read, write);
  assert(dma.service(1u) == 1u);
  assert((memory[14] & 0xFFFFu) == 0xBEEFu);

  // ARM7 timing code 2 is a card-style special event, not HBlank.
  NDSDMA arm7Dma(interrupts, Cpu::Arm7);
  arm7Dma.writeRegister(NDSDMA::kDmaBase, 4u);
  arm7Dma.writeRegister(NDSDMA::kDmaBase + 4u, 44u);
  arm7Dma.writeRegister(NDSDMA::kDmaBase + 8u, 1u);
  arm7Dma.writeRegister(NDSDMA::kDmaBase + 10u, 0xA400u);
  arm7Dma.trigger(1u, read, write);
  assert(arm7Dma.service(1u) == 0u);
  assert(memory[11] != 0x12345678u);
  memory[1] = 0x87654321u;
  arm7Dma.trigger(2u, read, write);
  assert(arm7Dma.service(1u) == 1u);
  assert(memory[11] == 0x87654321u);
  assert((interrupts.flags(Cpu::Arm7) & (1u << 8u)) == 0u);
  return 0;
}

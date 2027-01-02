#include <array>
#include <cassert>
#include <memory>
#include <vector>

#include "emulators/console/nds/NDSConsole.hh"

namespace {

void putWord(std::vector<uint8_t>& rom, std::size_t offset, uint32_t value) {
  for (unsigned i = 0; i < 4; ++i)
    rom[offset + i] = static_cast<uint8_t>(value >> (i * 8));
}

/// Both CPUs write a marker to main RAM, then loop forever.
std::vector<uint8_t> makeRom() {
  std::vector<uint8_t> rom(0x400, 0);
  putWord(rom, 0x20, 0x200);
  putWord(rom, 0x24, 0x02000000);
  putWord(rom, 0x28, 0x02000000);
  putWord(rom, 0x2C, 16);
  putWord(rom, 0x30, 0x300);
  putWord(rom, 0x34, 0x03800000);
  putWord(rom, 0x38, 0x03800000);
  putWord(rom, 0x3C, 16);
  // MOV r0,#0x02000000; MOV r1,#imm; STR r1,[r0,#0x100|0x104]; B .
  putWord(rom, 0x100, 0xC0DEC0DE); // Game Card DMA source marker.
  putWord(rom, 0x200, 0xE3A00402);
  putWord(rom, 0x204, 0xE3A0102A);
  putWord(rom, 0x208, 0xE5801100);
  putWord(rom, 0x20C, 0xEAFFFFFE);
  putWord(rom, 0x300, 0xE3A00402);
  putWord(rom, 0x304, 0xE3A01037);
  putWord(rom, 0x308, 0xE5801104);
  putWord(rom, 0x30C, 0xEAFFFFFE);
  return rom;
}

}  // namespace

int main() {
  const auto console = std::make_unique<NDSConsole>();
  std::vector<uint8_t> rom = makeRom();
  assert(!console->loadProgram(rom.data(), 0x100));
  assert(console->isHalted());

  assert(console->loadProgram(rom.data(), rom.size()));

  // Byte-lane writes must reach the 16-bit timer reload/control registers.
  auto& bus = console->bus();
  bus.write8(NDSBus::Cpu::Arm9, NDSTimer::kTimerBase, 0x34u);
  bus.write8(NDSBus::Cpu::Arm9, NDSTimer::kTimerBase + 1u, 0x12u);
  assert(bus.read16(NDSBus::Cpu::Arm9, NDSTimer::kTimerBase) == 0x1234u);
  bus.write8(NDSBus::Cpu::Arm9, NDSTimer::kTimerBase + 2u, 0xC1u);
  assert(bus.read16(NDSBus::Cpu::Arm9, NDSTimer::kTimerBase + 2u) == 0x00C1u);
  bus.write8(NDSBus::Cpu::Arm9, NDSTimer::kTimerBase + 2u, 0u);

  // A combined DMA count/control word write must start an immediate transfer.
  constexpr uint32_t dmaBase = NDSDMA::kDmaBase;
  bus.write32(NDSBus::Cpu::Arm9, NDSBus::kMainRamBase + 0x200u, 0xDEADBEEFu);
  bus.write32(NDSBus::Cpu::Arm9, dmaBase, NDSBus::kMainRamBase + 0x200u);
  bus.write32(NDSBus::Cpu::Arm9, dmaBase + 4u, NDSBus::kMainRamBase + 0x204u);
  bus.write32(NDSBus::Cpu::Arm9, dmaBase + 8u, (0x8400u << 16u) | 1u);
  // Immediate DMA is arbitrated asynchronously by the machine scheduler.
  console->stepFrame();
  assert(bus.read32(NDSBus::Cpu::Arm9, NDSBus::kMainRamBase + 0x204u) ==
         0xDEADBEEFu);

  // Game-card DMA uses different timing codes on ARM9 and ARM7.
  bus.write32(NDSBus::Cpu::Arm9, NDSBus::kMainRamBase + 0x220u, 0x1234ABCDu);
  bus.write16(NDSBus::Cpu::Arm7, NDSBus::kMainRamBase + 0x230u, 0xBEEFu);
  const uint32_t arm9Dma1 = dmaBase + 12u;
  bus.write32(NDSBus::Cpu::Arm9, arm9Dma1, NDSBus::kMainRamBase + 0x220u);
  bus.write32(NDSBus::Cpu::Arm9, arm9Dma1 + 4u,
              NDSBus::kMainRamBase + 0x224u);
  bus.write32(NDSBus::Cpu::Arm9, arm9Dma1 + 8u, (0xAC00u << 16u) | 1u);
  bus.write32(NDSBus::Cpu::Arm7, dmaBase, NDSBus::kMainRamBase + 0x230u);
  bus.write32(NDSBus::Cpu::Arm7, dmaBase + 4u, NDSBus::kMainRamBase + 0x232u);
  bus.write16(NDSBus::Cpu::Arm7, dmaBase + 8u, 1u);
  bus.write16(NDSBus::Cpu::Arm7, dmaBase + 10u, 0xA000u);
  console->requestDmaEvent(NDSConsole::DmaEvent::GameCard);
  console->stepFrame(); // service the queued game-card DMA request
  assert(bus.read32(NDSBus::Cpu::Arm9, NDSBus::kMainRamBase + 0x224u) ==
         0x1234ABCDu);
  assert(bus.read16(NDSBus::Cpu::Arm7, NDSBus::kMainRamBase + 0x232u) ==
         0xBEEFu);

  // A real ARM9 0xB7 READ DATA command raises Game Card readiness and
  // transfers CARD_DATA through the configured Game Card DMA channel.
  bus.write32(NDSBus::Cpu::Arm9, arm9Dma1,
              0x04100010u); // CARD_DATA
  bus.write32(NDSBus::Cpu::Arm9, arm9Dma1 + 4u,
              NDSBus::kMainRamBase + 0x240u);
  bus.write32(NDSBus::Cpu::Arm9, arm9Dma1 + 8u, (0xAC00u << 16u) | 1u);
  bus.write8(NDSBus::Cpu::Arm9, 0x040001A8u, 0xB7u);
  bus.write8(NDSBus::Cpu::Arm9, 0x040001A9u, 0u);
  bus.write8(NDSBus::Cpu::Arm9, 0x040001AAu, 0u);
  bus.write8(NDSBus::Cpu::Arm9, 0x040001ABu, 1u);
  bus.write8(NDSBus::Cpu::Arm9, 0x040001ACu, 0u);
  bus.write32(NDSBus::Cpu::Arm9, 0x040001A4u, 0x81000000u);
  console->stepFrame(); // CARD_DATA readiness queues DMA for the next bus slots
  assert(bus.read32(NDSBus::Cpu::Arm9, NDSBus::kMainRamBase + 0x240u) ==
         0xC0DEC0DEu);

  // The ARM7 sound-FIFO and ARM9 geometry-FIFO request codes stay CPU-local.
  bus.write32(NDSBus::Cpu::Arm7, dmaBase + 12u, NDSBus::kMainRamBase + 0x230u);
  bus.write32(NDSBus::Cpu::Arm7, dmaBase + 16u, NDSBus::kMainRamBase + 0x234u);
  bus.write16(NDSBus::Cpu::Arm7, dmaBase + 20u, 1u);
  bus.write16(NDSBus::Cpu::Arm7, dmaBase + 22u, 0xB000u);
  bus.write32(NDSBus::Cpu::Arm9, dmaBase + 24u,
              NDSBus::kMainRamBase + 0x220u);
  bus.write32(NDSBus::Cpu::Arm9, dmaBase + 28u,
              NDSBus::kMainRamBase + 0x228u);
  bus.write32(NDSBus::Cpu::Arm9, dmaBase + 32u, (0xBC00u << 16u) | 1u);
  console->requestDmaEvent(NDSConsole::DmaEvent::SoundFifo);
  console->requestDmaEvent(NDSConsole::DmaEvent::GeometryFifo);
  console->stepFrame(); // both peripheral requests are serviced asynchronously
  assert(bus.read16(NDSBus::Cpu::Arm7, NDSBus::kMainRamBase + 0x234u) ==
         0xBEEFu);
  assert(bus.read32(NDSBus::Cpu::Arm9, NDSBus::kMainRamBase + 0x228u) ==
         0x1234ABCDu);

  // The byte lane of IE is preserved, and DISPSTAT VBlank enable reaches IF.
  bus.write8(NDSBus::Cpu::Arm9, NDSInterruptController::kIeAddress + 1u, 0x01u);
  assert(bus.read16(NDSBus::Cpu::Arm9, NDSInterruptController::kIeAddress) ==
         0x0100u);
  bus.write16(NDSBus::Cpu::Arm9, 0x04000004u, 1u << 3u);
  bus.write16(NDSBus::Cpu::Arm7, 0x04000004u, 1u << 5u);
  assert((bus.read16(NDSBus::Cpu::Arm7, 0x04000004u) & (1u << 5u)) != 0u);
  assert((bus.read16(NDSBus::Cpu::Arm9, 0x04000004u) & (1u << 5u)) == 0u);
  // Frontend pointer input targets the lower display and is exposed by
  // the ARM7 touchscreen SPI ADC as X/Y and contact-pressure channels.
  console->setPointer(0u, 10, 20, true);
  console->setPointer(1u, 10, 20, true);
  bus.write16(NDSBus::Cpu::Arm7, 0x040001C0u, 0x8200u);
  bus.write8(NDSBus::Cpu::Arm7, 0x040001C2u, 0xD0u); // X channel
  assert(bus.read8(NDSBus::Cpu::Arm7, 0x040001C2u) == 5u);
  bus.write8(NDSBus::Cpu::Arm7, 0x040001C2u, 0u);
  assert(bus.read8(NDSBus::Cpu::Arm7, 0x040001C2u) == 0u);
  bus.write8(NDSBus::Cpu::Arm7, 0x040001C2u, 0x90u); // Y channel
  assert(bus.read8(NDSBus::Cpu::Arm7, 0x040001C2u) == 10u);
  bus.write8(NDSBus::Cpu::Arm7, 0x040001C2u, 0u);
  assert(bus.read8(NDSBus::Cpu::Arm7, 0x040001C2u) == 0u);
  bus.write8(NDSBus::Cpu::Arm7, 0x040001C2u, 0xB0u); // Z1 contact
  assert(bus.read8(NDSBus::Cpu::Arm7, 0x040001C2u) == 64u);
  bus.write8(NDSBus::Cpu::Arm7, 0x040001C2u, 0u);
  (void)bus.read8(NDSBus::Cpu::Arm7, 0x040001C2u);
  console->setPointer(1u, 10, 20, false);
  bus.write8(NDSBus::Cpu::Arm7, 0x040001C2u, 0xB0u);
  assert(bus.read8(NDSBus::Cpu::Arm7, 0x040001C2u) == 0u);
  bus.write8(NDSBus::Cpu::Arm7, 0x040001C2u, 0u);
  (void)bus.read8(NDSBus::Cpu::Arm7, 0x040001C2u);

  console->setAudioSampleRate(48000);
  console->stepFrame();
  assert(console->bus().read32(NDSBus::Cpu::Arm9, 0x02000100) == 0x2A);
  assert(console->bus().read32(NDSBus::Cpu::Arm9, 0x02000104) == 0x37);
  assert(console->audioFrameCount() >= 800 &&
         console->audioFrameCount() <= 804);
  assert(console->displayCount() == 2);
  assert(console->displayInfo(1).touchEnabled);
  assert(console->displayFramebuffer(2) == nullptr);
  assert((bus.read32(NDSBus::Cpu::Arm9, NDSInterruptController::kIfAddress) &
          1u) != 0u);
  assert(bus.read16(NDSBus::Cpu::Arm9, 0x04000006u) == 262u);
  assert(bus.read16(NDSBus::Cpu::Arm7, 0x04000006u) == 262u);
  bus.write8(NDSBus::Cpu::Arm9, NDSInterruptController::kIfAddress, 1u);
  assert((bus.read32(NDSBus::Cpu::Arm9, NDSInterruptController::kIfAddress) &
          1u) == 0u);

  putWord(rom, 0x28, 0x08000000);
  assert(!console->loadProgram(rom.data(), rom.size()));

  // Supplying both BIOS images selects the BIOS reset-vector boot path.
  std::array<uint8_t, 32u * 1024u> arm9Bios{};
  std::array<uint8_t, 16u * 1024u> arm7Bios{};
  arm9Bios[0] = 0xA9u;
  arm7Bios[0] = 0xA7u;
  assert(console->loadBios(NDSBus::Cpu::Arm9, arm9Bios.data(),
                           arm9Bios.size()));
  assert(console->loadBios(NDSBus::Cpu::Arm7, arm7Bios.data(),
                           arm7Bios.size()));
  auto biosRom = makeRom();
  assert(console->loadProgram(biosRom.data(), biosRom.size()));
  assert(console->bus().read8(NDSBus::Cpu::Arm9, 0xFFFF0000u) == 0xA9u);
  assert(console->bus().read8(NDSBus::Cpu::Arm7, 0x00000000u) == 0xA7u);
  assert(console->bus().read32(NDSBus::Cpu::Arm9, 0x02000100u) == 0u);
  assert(console->bus().read32(NDSBus::Cpu::Arm7, 0x02000104u) == 0u);
  return 0;
}

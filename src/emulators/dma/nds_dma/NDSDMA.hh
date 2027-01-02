#pragma once

#include "emulators/interrupt_controller/nds_interrupt_controller/NDSInterruptController.hh"

#include <array>
#include <cstdint>
#include <functional>

/// Four-channel DMA controller for one Nintendo DS processor.
/// Transfers are performed synchronously when their start condition is triggered.
class NDSDMA {
 public:
  using Cpu = NDSInterruptController::Cpu;
  using Read = std::function<uint32_t(uint32_t address, bool word)>;
  using Write =
      std::function<void(uint32_t address, uint32_t value, bool word)>;

  static constexpr uint32_t kDmaBase = 0x040000B0u;
  static constexpr unsigned kChannelCount = 4;

  NDSDMA(NDSInterruptController& interrupts, Cpu cpu);

  void reset();
  uint32_t readSource(unsigned channel) const;
  uint32_t readDestination(unsigned channel) const;
  uint16_t readCount(unsigned channel) const;
  uint16_t readControl(unsigned channel) const;

  uint32_t readRegister(uint32_t address) const;
  void writeRegister(uint32_t address, uint32_t value);
  void trigger(uint8_t timing, const Read& read, const Write& write);
  /// Advance the shared DMA engine by at most one bus transfer per budget unit.
  unsigned service(unsigned transferBudget = 1u);

 private:
  struct Channel {
    uint32_t source = 0;
    uint32_t destination = 0;
    uint32_t initialDestination = 0;
    uint16_t count = 0;
    uint16_t control = 0;
    bool active = false;
    bool pending = false;
    uint32_t remaining = 0;
  };

  NDSInterruptController& interrupts_;
  Cpu cpu_;
  std::array<Channel, kChannelCount> channels_{};
  Read read_{};
  Write write_{};

  uint32_t countMask(unsigned channel) const;
  uint8_t startTiming(uint16_t control) const;
  bool wordTransfer(uint16_t control) const;
  bool repeat(uint16_t control) const;
  uint8_t sourceMode(uint16_t control) const;
  uint8_t destinationMode(uint16_t control) const;
  uint32_t transferCount(unsigned channel, const Channel& item) const;
  void complete(unsigned channel, Channel& item);
};

#pragma once

#include "emulators/interrupt_controller/nds_interrupt_controller/NDSInterruptController.hh"

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>

/// Bidirectional ARM9/ARM7 IPC synchronization registers and 16-word FIFOs.
class NDSIPC {
 public:
  using Cpu = NDSInterruptController::Cpu;

  static constexpr uint32_t kSyncAddress = 0x04000180u;
  static constexpr uint32_t kFifoControlAddress = 0x04000184u;
  static constexpr uint32_t kFifoSendAddress = 0x04000188u;
  static constexpr uint32_t kFifoReceiveAddress = 0x04100000u;
  static constexpr std::size_t kFifoCapacity = 16;

  explicit NDSIPC(NDSInterruptController& interrupts);

  void reset();
  uint16_t readSync(Cpu cpu) const;
  void writeSync(Cpu cpu, uint16_t value);
  uint16_t readFifoControl(Cpu cpu) const;
  void writeFifoControl(Cpu cpu, uint16_t value);
  void send(Cpu cpu, uint32_t value);
  uint32_t receive(Cpu cpu);

 private:
  struct CpuState {
    uint8_t syncOutput = 0;
    bool syncIrqEnable = false;
    bool fifoEnabled = false;
    bool sendEmptyIrqEnable = false;
    bool receiveNotEmptyIrqEnable = false;
    bool error = false;
    uint32_t lastReceived = 0;
  };

  NDSInterruptController& interrupts_;
  std::array<CpuState, 2> state_{};
  // Queue index identifies its sender; the other CPU receives from it.
  std::array<std::deque<uint32_t>, 2> queues_{};
  std::array<bool, 2> sendEmptyCondition_{};
  std::array<bool, 2> receiveNotEmptyCondition_{};

  static std::size_t index(Cpu cpu);
  static Cpu other(Cpu cpu);
  void updateFifoIrqs();
};

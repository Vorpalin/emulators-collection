#include "emulators/ipc/nds_ipc/NDSIPC.hh"

NDSIPC::NDSIPC(NDSInterruptController& interrupts)
    : interrupts_(interrupts) {
  reset();
}

std::size_t NDSIPC::index(Cpu cpu) {
  return cpu == Cpu::Arm9 ? 0u : 1u;
}

NDSIPC::Cpu NDSIPC::other(Cpu cpu) {
  return cpu == Cpu::Arm9 ? Cpu::Arm7 : Cpu::Arm9;
}

void NDSIPC::reset() {
  state_ = {};
  for (auto& queue : queues_) queue.clear();
  sendEmptyCondition_.fill(false);
  receiveNotEmptyCondition_.fill(false);
}

uint16_t NDSIPC::readSync(Cpu cpu) const {
  const auto& local = state_[index(cpu)];
  const auto& remote = state_[index(other(cpu))];
  return static_cast<uint16_t>(remote.syncOutput |
                               (uint16_t{local.syncOutput} << 8u) |
                               (local.syncIrqEnable ? 0x4000u : 0u));
}

void NDSIPC::writeSync(Cpu cpu, uint16_t value) {
  auto& local = state_[index(cpu)];
  auto& remote = state_[index(other(cpu))];
  local.syncOutput = static_cast<uint8_t>((value >> 8u) & 0x0Fu);
  local.syncIrqEnable = (value & 0x4000u) != 0;
  if ((value & 0x2000u) != 0 && remote.syncIrqEnable)
    interrupts_.request(other(cpu), 1u << 16u);
}

uint16_t NDSIPC::readFifoControl(Cpu cpu) const {
  const auto i = index(cpu);
  const auto& local = state_[i];
  const auto& sendQueue = queues_[i];
  const auto& receiveQueue = queues_[index(other(cpu))];
  uint16_t value = 0;
  if (sendQueue.empty()) value |= 1u << 0u;
  if (sendQueue.size() == kFifoCapacity) value |= 1u << 1u;
  if (local.sendEmptyIrqEnable) value |= 1u << 2u;
  if (receiveQueue.empty()) value |= 1u << 8u;
  if (receiveQueue.size() == kFifoCapacity) value |= 1u << 9u;
  if (local.receiveNotEmptyIrqEnable) value |= 1u << 10u;
  if (local.error) value |= 1u << 14u;
  if (local.fifoEnabled) value |= 1u << 15u;
  return value;
}

void NDSIPC::writeFifoControl(Cpu cpu, uint16_t value) {
  auto& local = state_[index(cpu)];
  if ((value & (1u << 3u)) != 0) {
    // IPCFIFOCNT bit 3 clears this CPU's send FIFO only. The receive-data
    // latch is independent and remains readable while the FIFO is empty.
    queues_[index(cpu)].clear();
  }
  local.sendEmptyIrqEnable = (value & (1u << 2u)) != 0;
  local.receiveNotEmptyIrqEnable = (value & (1u << 10u)) != 0;
  if ((value & (1u << 14u)) != 0) local.error = false;
  local.fifoEnabled = (value & (1u << 15u)) != 0;
  updateFifoIrqs();
}

void NDSIPC::send(Cpu cpu, uint32_t value) {
  auto& local = state_[index(cpu)];
  if (!local.fifoEnabled) return;
  auto& queue = queues_[index(cpu)];
  if (queue.size() == kFifoCapacity) {
    local.error = true;
    return;
  }
  queue.push_back(value);
  updateFifoIrqs();
}

uint32_t NDSIPC::receive(Cpu cpu) {
  auto& local = state_[index(cpu)];
  auto& queue = queues_[index(other(cpu))];
  if (!local.fifoEnabled) return local.lastReceived;
  if (queue.empty()) {
    local.error = true;
    return local.lastReceived;
  }
  local.lastReceived = queue.front();
  queue.pop_front();
  updateFifoIrqs();
  return local.lastReceived;
}

void NDSIPC::updateFifoIrqs() {
  for (Cpu cpu : {Cpu::Arm9, Cpu::Arm7}) {
    const auto i = index(cpu);
    const auto& local = state_[i];
    const bool sendEmpty = local.fifoEnabled && local.sendEmptyIrqEnable &&
                           queues_[i].empty();
    const bool receiveNotEmpty = local.fifoEnabled &&
                                 local.receiveNotEmptyIrqEnable &&
                                 !queues_[index(other(cpu))].empty();
    if (sendEmpty && !sendEmptyCondition_[i])
      interrupts_.request(cpu, 1u << 17u);
    if (receiveNotEmpty && !receiveNotEmptyCondition_[i])
      interrupts_.request(cpu, 1u << 18u);
    sendEmptyCondition_[i] = sendEmpty;
    receiveNotEmptyCondition_[i] = receiveNotEmpty;
  }
}

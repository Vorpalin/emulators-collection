#include "emulators/ipc/nds_ipc/NDSIPC.hh"

#include <cassert>
#include <cstdint>

int main() {
  NDSInterruptController interrupts;
  NDSIPC ipc(interrupts);
  using Cpu = NDSIPC::Cpu;

  assert((ipc.readFifoControl(Cpu::Arm9) & 0x101u) == 0x101u);
  ipc.writeFifoControl(Cpu::Arm9, 0x8400u);
  ipc.writeFifoControl(Cpu::Arm7, 0x8400u);
  ipc.send(Cpu::Arm9, 0x12345678u);
  ipc.send(Cpu::Arm9, 0xAABBCCDDu);
  assert((ipc.readFifoControl(Cpu::Arm7) & (1u << 8u)) == 0);
  assert(ipc.receive(Cpu::Arm7) == 0x12345678u);
  assert(ipc.receive(Cpu::Arm7) == 0xAABBCCDDu);
  assert((ipc.readFifoControl(Cpu::Arm7) & (1u << 8u)) != 0);

  // The two directions have independent queues.
  ipc.send(Cpu::Arm7, 0xCAFEBABEu);
  assert(ipc.receive(Cpu::Arm9) == 0xCAFEBABEu);

  // FIFO capacity is 16 words; overflow sets the sender's error flag.
  for (uint32_t i = 0; i < NDSIPC::kFifoCapacity; ++i) ipc.send(Cpu::Arm9, i);
  assert((ipc.readFifoControl(Cpu::Arm9) & (1u << 1u)) != 0);
  ipc.send(Cpu::Arm9, 99u);
  assert((ipc.readFifoControl(Cpu::Arm9) & (1u << 14u)) != 0);
  ipc.writeFifoControl(Cpu::Arm9, 0xC000u);
  assert((ipc.readFifoControl(Cpu::Arm9) & (1u << 0u)) != 0);
  assert((ipc.readFifoControl(Cpu::Arm9) & (1u << 14u)) == 0);

  // Reading an enabled empty FIFO returns the previous word and sets error.
  assert(ipc.receive(Cpu::Arm7) == 0xAABBCCDDu);
  assert((ipc.readFifoControl(Cpu::Arm7) & (1u << 14u)) != 0);

  // IPCSYNC exposes the remote nibble and can request the remote IRQ.
  ipc.writeSync(Cpu::Arm7, 0x4A00u);
  assert((ipc.readSync(Cpu::Arm9) & 0x0Fu) == 0x0Au);
  ipc.writeSync(Cpu::Arm9, 0x6000u);
  assert((interrupts.flags(Cpu::Arm7) & (1u << 16u)) != 0);

  // Disabling FIFO suppresses writes and makes reads non-destructive.
  ipc.writeFifoControl(Cpu::Arm9, 0u);
  ipc.send(Cpu::Arm9, 0x55u);
  assert((ipc.readFifoControl(Cpu::Arm9) & 1u) != 0);
}

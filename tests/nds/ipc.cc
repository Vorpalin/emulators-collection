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
  ipc.writeFifoControl(Cpu::Arm9, 0xC008u);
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

  // Clearing a send FIFO must not erase the sender's last received word.
  ipc.send(Cpu::Arm7, 0x13579BDFu);
  assert(ipc.receive(Cpu::Arm9) == 0x13579BDFu);
  ipc.send(Cpu::Arm9, 0x2468ACE0u);
  ipc.writeFifoControl(Cpu::Arm9, 0x8008u); // clear ARM9 send FIFO
  assert(ipc.receive(Cpu::Arm9) == 0x13579BDFu);

  // Disabling FIFO suppresses writes and makes reads non-destructive.
  ipc.writeFifoControl(Cpu::Arm9, 0u);
  ipc.send(Cpu::Arm9, 0x55u);
  assert((ipc.readFifoControl(Cpu::Arm9) & 1u) != 0);
  assert(ipc.receive(Cpu::Arm9) == 0x13579BDFu);

  // FIFO IRQs are edge-triggered: non-empty is signalled once per empty->non-empty
  // transition, while send-empty is signalled when the peer drains the queue.
  interrupts.reset();
  ipc.reset();
  ipc.writeFifoControl(Cpu::Arm9, (1u << 15u) | (1u << 2u));
  ipc.writeFifoControl(Cpu::Arm7, (1u << 15u) | (1u << 10u));
  assert((interrupts.flags(Cpu::Arm9) & (1u << 17u)) != 0u);
  interrupts.acknowledge(Cpu::Arm9, 1u << 17u);
  ipc.send(Cpu::Arm9, 0x11111111u);
  assert((interrupts.flags(Cpu::Arm7) & (1u << 18u)) != 0u);
  interrupts.acknowledge(Cpu::Arm7, 1u << 18u);
  ipc.send(Cpu::Arm9, 0x22222222u);
  assert((interrupts.flags(Cpu::Arm7) & (1u << 18u)) == 0u);
  assert(ipc.receive(Cpu::Arm7) == 0x11111111u);
  assert((interrupts.flags(Cpu::Arm7) & (1u << 18u)) == 0u);
  assert(ipc.receive(Cpu::Arm7) == 0x22222222u);
  assert((interrupts.flags(Cpu::Arm9) & (1u << 17u)) != 0u);
  interrupts.acknowledge(Cpu::Arm7, 1u << 18u);
  ipc.send(Cpu::Arm9, 0x33333333u);
  assert((interrupts.flags(Cpu::Arm7) & (1u << 18u)) != 0u);
}

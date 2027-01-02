#include "emulators/bios/nds_hle/NDSHleBios.hh"

#include <limits>
#include <vector>

#include "emulators/bus/nds_bus/NDSBus.hh"

namespace {

constexpr uint32_t kMarker = 0x454C484Eu;  // "NHLE"
constexpr std::size_t kMarkerOffset = 0x100u;

void put(std::vector<uint8_t>& image, std::size_t offset, uint32_t word) {
  for (unsigned i = 0; i < 4u; ++i)
    image[offset + i] = static_cast<uint8_t>(word >> (i * 8u));
}

// Vector 18h branches to a trampoline calling the game's handler.
std::vector<uint8_t> image(NDSBus::Cpu cpu) {
  std::vector<uint8_t> data(cpu == NDSBus::Cpu::Arm9 ? 32u * 1024u
                                                     : 16u * 1024u);
  put(data, 0x08u, 0xE1B0F00Eu);  // SWI: movs pc, lr
  put(data, 0x18u, 0xEA000000u);  // b 0x20
  put(data, kMarkerOffset, kMarker);
  std::size_t at = 0x20u;
  const auto emit = [&data, &at](uint32_t word) {
    put(data, at, word);
    at += 4u;
  };
  emit(0xE92D500Fu);  // stmfd sp!, {r0-r3, r12, lr}
  if (cpu == NDSBus::Cpu::Arm9) {
    emit(0xEE190F11u);  // mrc p15, 0, r0, c9, c1, 0  (DTCM base)
    emit(0xE1A00620u);  // mov r0, r0, lsr #12
    emit(0xE1A00600u);  // mov r0, r0, lsl #12
    emit(0xE2800901u);  // add r0, r0, #0x4000
  } else {
    emit(0xE3A00301u);  // mov r0, #0x04000000
  }
  emit(0xE28FE000u);  // add lr, pc, #0
  emit(0xE510F004u);  // ldr pc, [r0, #-4]
  emit(0xE8BD500Fu);  // ldmfd sp!, {r0-r3, r12, lr}
  emit(0xE25EF004u);  // subs pc, lr, #4
  return data;
}

// Output in halfwords, as the VRAM-safe variants require.
void store(const NDSHleBios::Cpu& cpu, uint32_t destination,
           const std::vector<uint8_t>& data) {
  std::size_t i = 0;
  for (; i + 1u < data.size(); i += 2u)
    cpu.write16(destination + static_cast<uint32_t>(i),
                static_cast<uint16_t>(data[i] | (data[i + 1u] << 8u)));
  if (i < data.size())
    cpu.write8(destination + static_cast<uint32_t>(i), data[i]);
}

void lz77(const NDSHleBios::Cpu& cpu) {
  uint32_t source = cpu.reg(0);
  const std::size_t size = cpu.read32(source) >> 8u;
  source += 4u;
  if (size > 4u * 1024u * 1024u) return;
  std::vector<uint8_t> out;
  out.reserve(size);
  while (out.size() < size) {
    const uint8_t flags = cpu.read8(source++);
    for (unsigned bit = 0; bit < 8u && out.size() < size; ++bit) {
      if ((flags & (0x80u >> bit)) == 0u) {
        out.push_back(cpu.read8(source++));
        continue;
      }
      const uint8_t first = cpu.read8(source++);
      const uint8_t second = cpu.read8(source++);
      const std::size_t back = (((first & 0xFu) << 8u) | second) + 1u;
      unsigned length = (first >> 4u) + 3u;
      if (back > out.size()) return;
      while (length-- != 0u && out.size() < size)
        out.push_back(out[out.size() - back]);
    }
  }
  store(cpu, cpu.reg(1), out);
}

void runLength(const NDSHleBios::Cpu& cpu) {
  uint32_t source = cpu.reg(0);
  const std::size_t size = cpu.read32(source) >> 8u;
  source += 4u;
  if (size > 4u * 1024u * 1024u) return;
  std::vector<uint8_t> out;
  while (out.size() < size) {
    const uint8_t flag = cpu.read8(source++);
    const bool run = (flag & 0x80u) != 0u;
    unsigned length = (flag & 0x7Fu) + (run ? 3u : 1u);
    const uint8_t value = run ? cpu.read8(source++) : 0u;
    while (length-- != 0u && out.size() < size)
      out.push_back(run ? value : cpu.read8(source++));
  }
  store(cpu, cpu.reg(1), out);
}

void copy(const NDSHleBios::Cpu& cpu, bool fast) {
  uint32_t source = cpu.reg(0);
  uint32_t destination = cpu.reg(1);
  const uint32_t control = cpu.reg(2);
  const bool fill = (control & (1u << 24u)) != 0u;
  const bool word = fast || (control & (1u << 26u)) != 0u;
  uint32_t count = control & 0x1FFFFFu;
  if (fast) count = (count + 7u) & ~7u;
  const uint32_t step = word ? 4u : 2u;
  source &= ~(step - 1u);
  destination &= ~(step - 1u);
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t from = fill ? source : source + i * step;
    if (word)
      cpu.write32(destination + i * step, cpu.read32(from));
    else
      cpu.write16(destination + i * step, cpu.read16(from));
  }
}

void divide(const NDSHleBios::Cpu& cpu) {
  const auto numerator = static_cast<int32_t>(cpu.reg(0));
  const auto denominator = static_cast<int32_t>(cpu.reg(1));
  if (denominator == 0) return;  // The real BIOS never returns.
  const int64_t quotient = int64_t{numerator} / denominator;
  const int64_t remainder = int64_t{numerator} % denominator;
  cpu.setReg(0, static_cast<uint32_t>(quotient));
  cpu.setReg(1, static_cast<uint32_t>(remainder));
  cpu.setReg(3, static_cast<uint32_t>(quotient < 0 ? -quotient : quotient));
}

void squareRoot(const NDSHleBios::Cpu& cpu) {
  const uint32_t value = cpu.reg(0);
  uint32_t root = 0;
  for (uint32_t bit = 0x8000u; bit != 0u; bit >>= 1u) {
    const uint32_t trial = root | bit;
    if (uint64_t{trial} * trial <= value) root = trial;
  }
  cpu.setReg(0, root);
}

void crc16(const NDSHleBios::Cpu& cpu) {
  uint32_t crc = cpu.reg(0) & 0xFFFFu;
  const uint32_t source = cpu.reg(1);
  const uint32_t size = cpu.reg(2) & 0xFFFFFFu;
  for (uint32_t i = 0; i < size; ++i) {
    crc ^= cpu.read8(source + i);
    for (unsigned bit = 0; bit < 8u; ++bit)
      crc = (crc >> 1u) ^ ((crc & 1u) != 0u ? 0xA001u : 0u);
  }
  cpu.setReg(0, crc);
}

void waitForInterrupt(const NDSHleBios::Cpu& cpu, NDSHleBios::State& state) {
  const uint32_t address = cpu.interruptFlagsAddress();
  const uint32_t mask = cpu.reg(1);
  uint32_t flags = cpu.read32(address);
  cpu.enableInterrupts();
  // Old flags are discarded once, not on each re-check after waking.
  if (!state.waiting && cpu.reg(0) != 0u) {
    flags &= ~mask;
    cpu.write32(address, flags);
  }
  if ((flags & mask) != 0u) {
    cpu.write32(address, flags & ~mask);
    state.waiting = false;
    return;
  }
  state.waiting = true;
  state.halted = true;
  cpu.repeatCall();
}

}  // namespace

void NDSHleBios::install(NDSBus& bus) {
  for (const auto cpu : {NDSBus::Cpu::Arm9, NDSBus::Cpu::Arm7}) {
    if (bus.biosSize(cpu) != 0u) continue;
    const auto data = image(cpu);
    bus.loadBios(cpu, data.data(), data.size());
  }
}

bool NDSHleBios::installed(const NDSBus& bus) {
  return bus.read32(NDSBus::Cpu::Arm9, 0xFFFF0000u + kMarkerOffset) ==
             kMarker ||
         bus.read32(NDSBus::Cpu::Arm7, kMarkerOffset) == kMarker;
}

void NDSHleBios::call(uint32_t number, const Cpu& cpu, State& state) {
  if (number < state.calls.size()) ++state.calls[number];
  switch (number) {
    case 0x04u:  // IntrWait
      waitForInterrupt(cpu, state);
      break;
    case 0x05u:  // VBlankIntrWait
      if (!state.waiting) {
        cpu.setReg(0, 1u);
        cpu.setReg(1, 1u);
      }
      waitForInterrupt(cpu, state);
      break;
    case 0x02u:  // Halt
      state.halted = true;
      break;
    case 0x06u:  // Div: signed R0 / R1
      divide(cpu);
      break;
    case 0x07u: {  // DivArm: signed R1 / R0
      const uint32_t numerator = cpu.reg(0);
      cpu.setReg(0, cpu.reg(1));
      cpu.setReg(1, numerator);
      divide(cpu);
      break;
    }
    case 0x08u:
      squareRoot(cpu);
      break;
    case 0x0Bu:
      copy(cpu, false);
      break;
    case 0x0Cu:
      copy(cpu, true);
      break;
    case 0x0Du:  // GetBiosChecksum (replacement BIOS signature)
      cpu.setReg(0, 0xBAAE187Fu);
      break;
    case 0x0Fu:  // IsDebugger
      cpu.setReg(0, 0u);
      break;
    case 0x11u:
    case 0x12u:  // Read callbacks are ignored; the source is read directly.
      lz77(cpu);
      break;
    case 0x14u:
    case 0x15u:
      runLength(cpu);
      break;
    default:  // WaitByLoop and unimplemented calls.
      break;
  }
}

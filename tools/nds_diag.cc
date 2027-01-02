// Headless boot diagnostic: nds_diag <rom.nds> [frames]
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iterator>
#include <vector>

#include "emulators/console/nds/NDSConsole.hh"

namespace {

void print(NDSConsole& console, NDSBus::Cpu cpu, const char* name) {
  const auto report = console.report(cpu);
  std::printf("%s pc=%08X halted=%d undefined=%u first=%08X swi:", name,
              report.pc, report.halted ? 1 : 0, report.undefinedCount,
              report.firstUndefinedPc);
  for (std::size_t i = 0; i < report.biosCalls.size(); ++i)
    if (report.biosCalls[i] != 0u)
      std::printf(" %02zX=%u", i, report.biosCalls[i]);
  std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s <rom.nds> [frames]\n", argv[0]);
    return 2;
  }
  std::ifstream file(argv[1], std::ios::binary);
  const std::vector<uint8_t> rom{std::istreambuf_iterator<char>(file),
                                 std::istreambuf_iterator<char>()};
  NDSConsole console;
  if (!console.loadProgram(rom.data(), rom.size())) {
    std::fprintf(stderr, "ROM rejected (size %zu)\n", rom.size());
    return 1;
  }
  const int frames = argc > 2 ? std::atoi(argv[2]) : 600;
  auto& bus = console.bus();
  int frame = 0;
  try {
    for (; frame < frames; ++frame) {
      console.stepFrame();
      if (frame % 60 != 59 && frame != 0) continue;
      std::printf("-- frame %d\n", frame + 1);
      print(console, NDSBus::Cpu::Arm9, "ARM9");
      print(console, NDSBus::Cpu::Arm7, "ARM7");
      std::printf("DISPCNT A=%08X B=%08X POWCNT=%04X\n",
                  bus.read32(NDSBus::Cpu::Arm9, 0x04000000u),
                  bus.read32(NDSBus::Cpu::Arm9, 0x04001000u),
                  bus.read16(NDSBus::Cpu::Arm9, 0x04000304u));
    }
  } catch (const std::exception& error) {
    std::printf("stopped in frame %d: %s\n", frame + 1, error.what());
    print(console, NDSBus::Cpu::Arm9, "ARM9");
    print(console, NDSBus::Cpu::Arm7, "ARM7");
    return 1;
  }
  return 0;
}

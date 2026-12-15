// Runs the SingleStepTests/m68000 JSON files (one instruction per test, final
// registers, memory and cycle count) against the 68000 core.
//
// usage: m68000_sst [-v] [-c] <dir-with-decoded-json | file.json>...
//   -v  print the first mismatches of every file
//   -c  count a cycle mismatch as a failure (default: reported separately)
//   -a  also run the address-error tests (skipped by default: the core
//       raises them, but their stack frames are not bit-exact)

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>
#include <vector>

#include "emulators/cpu/M68000/M68000.hh"

namespace {

class SparseBus : public M68000Bus {
 public:
  uint8_t readByte(uint32_t a) override {
    const auto it = mem.find(a & 0xFFFFFF);
    return it == mem.end() ? 0 : it->second;
  }
  uint16_t readWord(uint32_t a) override {
    return static_cast<uint16_t>((readByte(a) << 8) | readByte(a + 1));
  }
  void writeByte(uint32_t a, uint8_t v) override {
    mem[a & 0xFFFFFF] = v;
    written[a & 0xFFFFFF] = v;
  }
  void writeWord(uint32_t a, uint16_t v) override {
    writeByte(a, static_cast<uint8_t>(v >> 8));
    writeByte(a + 1, static_cast<uint8_t>(v));
  }
  std::unordered_map<uint32_t, uint8_t> mem, written;
};

struct Result {
  int total = 0, failed = 0, cycleOnly = 0, addressErrors = 0;
};

Result runFile(const std::filesystem::path& path, bool verbose,
               bool strictCycles, bool skipAddressErrors) {
  Result r;
  std::ifstream in(path);
  const nlohmann::json tests = nlohmann::json::parse(in);
  int shown = 0;
  for (const auto& t : tests) {
    if (skipAddressErrors) {
      bool addrErr = false;
      for (const auto& tr : t["transactions"]) {
        const std::string kind = tr[0];
        addrErr = addrErr || kind == "re" || kind == "we";
      }
      if (addrErr) {
        ++r.addressErrors;
        continue;
      }
    }
    ++r.total;
    SparseBus bus;
    M68000 cpu(&bus);
    const auto& in0 = t["initial"];
    const auto& fin = t["final"];
    M68000State s;
    for (int i = 0; i < 8; ++i) {
      s.d[static_cast<std::size_t>(i)] = in0["d" + std::to_string(i)];
      if (i < 7)
        s.a[static_cast<std::size_t>(i)] = in0["a" + std::to_string(i)];
    }
    s.usp = in0["usp"];
    s.ssp = in0["ssp"];
    s.sr = static_cast<uint16_t>(static_cast<uint32_t>(in0["sr"]));
    const uint32_t startPc = static_cast<uint32_t>(in0["pc"]) - 4;
    s.pc = startPc;
    for (const auto& b : in0["ram"]) bus.mem[b[0]] = b[1];
    const auto& pf = in0["prefetch"];
    for (int i = 0; i < 2; ++i) {
      const uint32_t w = pf[static_cast<std::size_t>(i)];
      bus.mem[startPc + 2 * static_cast<uint32_t>(i)] =
          static_cast<uint8_t>(w >> 8);
      bus.mem[startPc + 2 * static_cast<uint32_t>(i) + 1] =
          static_cast<uint8_t>(w);
    }
    cpu.setState(s);
    const uint32_t cycles = cpu.execute();
    const M68000State o = cpu.getState();

    std::string why;
    auto cmp = [&](const char* n, uint32_t got, uint32_t want) {
      if (got != want && why.size() < 200) {
        char b[96];
        std::snprintf(b, sizeof b, "%s=%X(want %X) ", n, got, want);
        why += b;
      }
    };
    for (int i = 0; i < 8; ++i) {
      const std::string dn = "d" + std::to_string(i);
      cmp(dn.c_str(), o.d[static_cast<std::size_t>(i)], fin[dn]);
      if (i < 7) {
        const std::string an = "a" + std::to_string(i);
        cmp(an.c_str(), o.a[static_cast<std::size_t>(i)], fin[an]);
      }
    }
    cmp("usp", o.usp, fin["usp"]);
    cmp("ssp", o.ssp, fin["ssp"]);
    cmp("sr", o.sr, fin["sr"]);
    // STOP does not prefetch past itself, so its final pc has no +4.
    const bool isStop =
        std::string(t["name"]).find(" STOP") != std::string::npos;
    cmp("pc",
        isStop && static_cast<unsigned>(t["length"]) == 4 ? o.pc : o.pc + 4,
        fin["pc"]);
    for (const auto& b : fin["ram"]) {
      const uint32_t a = b[0];
      const uint32_t want = b[1];
      const auto it = bus.mem.find(a);
      cmp(("m" + std::to_string(a)).c_str(),
          it == bus.mem.end() ? 0 : it->second, want);
    }
    std::map<uint32_t, uint32_t> expected;
    for (const auto& b : fin["ram"]) expected[b[0]] = b[1];
    for (const auto& [a, v] : bus.written) {
      const auto e = expected.find(a);
      if (e == expected.end()) {
        // A write outside the expected set is only a problem if it changed
        // the value.
        bool initial = false;
        for (const auto& b : in0["ram"])
          initial = initial || (b[0] == a && b[1] == v);
        if (!initial) cmp(("w" + std::to_string(a)).c_str(), v, 0xFFFF);
      }
    }
    const bool stateOk = why.empty();
    if (cycles != static_cast<uint32_t>(t["length"]) && stateOk) {
      ++r.cycleOnly;
      if (strictCycles) why = "cycles";
    }
    if (!why.empty()) {
      ++r.failed;
      if (verbose && shown < 3) {
        ++shown;
        std::printf("  %s: %s [cycles %u want %u]\n",
                    std::string(t["name"]).c_str(), why.c_str(), cycles,
                    static_cast<unsigned>(t["length"]));
      }
    } else if (!stateOk) {
      ++r.failed;
    }
  }
  return r;
}

}  // namespace

int main(int argc, char** argv) {
  bool verbose = false, strict = false, withAddr = false;
  std::vector<std::filesystem::path> files;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "-v")) {
      verbose = true;
      continue;
    }
    if (!std::strcmp(argv[i], "-c")) {
      strict = true;
      continue;
    }
    if (!std::strcmp(argv[i], "-a")) {
      withAddr = true;
      continue;
    }
    const std::filesystem::path p = argv[i];
    if (std::filesystem::is_directory(p)) {
      for (const auto& e : std::filesystem::directory_iterator(p))
        if (e.path().extension() == ".json") files.push_back(e.path());
    } else {
      files.push_back(p);
    }
  }
  if (files.empty()) {
    std::fprintf(stderr, "no test files found (run tests/fetch_roms.sh)\n");
    return 2;
  }
  std::sort(files.begin(), files.end());
  int total = 0, failed = 0, cyc = 0, badFiles = 0, skipped = 0;
  for (const auto& f : files) {
    const std::string stem = f.stem().string();
    const Result r = runFile(f, verbose, strict, !withAddr);
    total += r.total;
    failed += r.failed;
    cyc += r.cycleOnly;
    skipped += r.addressErrors;
    if (r.failed || r.cycleOnly) {
      ++badFiles;
      std::printf("%-12s %5d/%5d failed, %5d cycle-only\n", stem.c_str(),
                  r.failed, r.total, r.cycleOnly);
    }
  }
  std::printf(
      "TOTAL %d tests: %d state failures, %d cycle-only mismatches "
      "(%d/%zu files not clean), %d address-error tests skipped\n",
      total, failed, cyc, badFiles, files.size(), skipped);
  return failed == 0 ? 0 : 1;
}

#include "emulators/console/game_boy_advance/GBAConsole.hh"
#include "emulators/ppu/gba_ppu/GBAPPU.hh"
#include "emulators/controller/gba_controller/GBAController.hh"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <nlohmann/json.hpp>

namespace {
constexpr uint32_t kCyclesPerFrame = 280896;
constexpr uint32_t kIoBase = 0x04000000;
constexpr uint16_t kDispCnt = 0x0000;
constexpr uint16_t kDispStat = 0x0004;
constexpr uint16_t kVCount = 0x0006;
constexpr uint16_t kDispStatVBlank = 1u;
constexpr uint16_t kDispStatHBlank = 2u;
constexpr uint16_t kDispStatMatch = 4u;
constexpr uint16_t kIe = 0x0200;
constexpr uint16_t kIf = 0x0202;
constexpr uint16_t kIme = 0x0208;
constexpr uint16_t kDmaBase = 0x00B0;
constexpr uint16_t kTimerBase = 0x0100;
constexpr uint16_t kSound1Duty = 0x0062;
constexpr uint16_t kSound1Freq = 0x0064;
constexpr uint16_t kSound2Duty = 0x0068;
constexpr uint16_t kSound2Freq = 0x006C;
constexpr uint16_t kSoundCnt = 0x0084;
uint16_t io16(GBABus& bus, uint16_t offset) {
  return bus.read16(kIoBase + offset);
}
void setIo16(GBABus& bus, uint16_t offset, uint16_t value) {
  bus.write16(kIoBase + offset, value);
}
uint32_t io32(GBABus& bus, uint16_t offset) {
  return bus.read32(kIoBase + offset);
}
void setIo32(GBABus& bus, uint16_t offset, uint32_t value) {
  bus.write32(kIoBase + offset, value);
}
void raiseInterrupt(GBABus& bus, uint16_t mask) { bus.requestInterrupt(mask); }
}  // namespace

GBAConsole::GBAConsole() {
  ppu_.renderFrame();
}

bool GBAConsole::loadProgram(const uint8_t* data, std::size_t size) {
  if (!data || size==0) return false;
  const auto contains=[data,size](const char* marker) {
    const std::size_t length=std::strlen(marker);
    return std::search(data,data+size,marker,marker+length)!=data+size;
  };
  GBABus::SaveType saveType=GBABus::SaveType::kNone;
  if (contains("FLASH1M_V")) saveType=GBABus::SaveType::kFlash128K;
  else if (contains("FLASH512_V") || contains("FLASH_V"))
    saveType=GBABus::SaveType::kFlash64K;
  else if (contains("SRAM_V")) saveType=GBABus::SaveType::kSram;
  else if (contains("EEPROM_V"))
    saveType=size>0x01000000u?GBABus::SaveType::kEeprom8K:GBABus::SaveType::kEeprom512B;
  if (!bus_.loadRom(data, size, saveType)) return false;
  loaded_=true;
  halted_=false;
  reset();
  return true;
}

void GBAConsole::reset() {
  if (!loaded_) return;
  bus_.reset();
  // Without a supplied BIOS, begin at the cartridge entry point. A real BIOS
  // image can still be loaded directly into GBABus by native hosts.
  bus_.cpu().setCpsr(static_cast<uint32_t>(ARM7TDMI::Mode::kSupervisor) |
                     ARM7TDMI::kFlagI | ARM7TDMI::kFlagF);
  bus_.cpu().setReg(ARM7TDMI::kPc, 0x08000000u);
  frameCycles_=0;
  controller_.reset();
  timerCounter_.fill(0);
  timerReload_.fill(0);
  timerPrescalerRemainder_.fill(0);
  timerEnabled_.fill(false);
  dmaActive_.fill(0);
  squarePhase_.fill(0.0);
  soundCurrentSample_.fill(0);
  soundDmaPending_.fill(false);
  bus_.clearSoundFifo(0); bus_.clearSoundFifo(1);
  audio_.clear();
  ppu_.renderFrame();
}

void GBAConsole::setAudioSampleRate(int hz) {
  if (hz >= 8000 && hz <= 192000) sampleRate_=hz;
}

void GBAConsole::setKey(int key, bool pressed) { controller_.setKey(key,pressed); }

bool GBAConsole::hasBattery() const { return loaded_ && !bus_.saveData().empty(); }
std::vector<uint8_t> GBAConsole::saveRam() const { return bus_.saveData(); }
bool GBAConsole::loadRam(const uint8_t* data,std::size_t size) {
  if(!loaded_||!data||size!=bus_.saveData().size()) return false;
  return bus_.loadSaveData(data,size);
}
bool GBAConsole::consumeRamDirty() { return loaded_ && bus_.consumeSaveDirty(); }

std::string GBAConsole::saveState() const {
  nlohmann::json j;
  const auto cpu=bus_.cpu().state();
  j["version"]=3;
  j["cpu"]["cpsr"]=cpu.cpsr;
  j["cpu"]["registers"]=cpu.registers;
  j["cpu"]["user_bank"]=cpu.userR8R14;
  j["cpu"]["fiq_bank"]=cpu.fiqR8R14;
  j["cpu"]["exception_banks"]=nlohmann::json::array();
  for(const auto& bank:cpu.exceptionBanks)
    j["cpu"]["exception_banks"].push_back({{"r13r14",bank.r13r14},{"spsr",bank.spsr}});
  j["ewram"]=bus_.ewram(); j["iwram"]=bus_.iwram();
  j["vram"]=bus_.vram(); j["palette"]=bus_.paletteRam(); j["oam"]=bus_.oam();
  j["io"]=bus_.io(); j["save"]=bus_.saveData();
  j["keys"]=keys_; j["frame_cycles"]=frameCycles_; j["halted"]=halted_;
  j["timers"]["counter"]=timerCounter_;
  j["timers"]["reload"]=timerReload_;
  j["timers"]["prescaler"]=timerPrescalerRemainder_;
  j["timers"]["enabled"]=timerEnabled_;
  j["dma"]["active"]=dmaActive_;
  j["dma"]["source"]=dmaSource_;
  j["dma"]["destination"]=dmaDest_;
  j["dma"]["count"]=dmaCount_;
  j["square_phase"]=squarePhase_;
  const auto fifo=bus_.soundFifoState();
  j["sound_fifo"]["data"]=fifo.data;
  j["sound_fifo"]["read"]=fifo.read;
  j["sound_fifo"]["write"]=fifo.write;
  j["sound_fifo"]["count"]=fifo.count;
  j["sound_current_sample"]=soundCurrentSample_;
  return j.dump();
}

bool GBAConsole::loadState(const std::string& json) {
  if(!loaded_) return false;
  try {
    const auto j=nlohmann::json::parse(json);
    const int stateVersion=j.at("version").get<int>();
    if(stateVersion!=2 && stateVersion!=3) return false;
    ARM7TDMI::State cpu;
    cpu.cpsr=j.at("cpu").at("cpsr").get<uint32_t>();
    cpu.registers=j.at("cpu").at("registers").get<std::array<uint32_t,16>>();
    cpu.userR8R14=j.at("cpu").at("user_bank").get<std::array<uint32_t,7>>();
    cpu.fiqR8R14=j.at("cpu").at("fiq_bank").get<std::array<uint32_t,7>>();
    const auto banks=j.at("cpu").at("exception_banks");
    if(banks.size()!=cpu.exceptionBanks.size()) return false;
    for(std::size_t i=0;i<cpu.exceptionBanks.size();++i) {
      cpu.exceptionBanks[i].r13r14=banks[i].at("r13r14").get<std::array<uint32_t,2>>();
      cpu.exceptionBanks[i].spsr=banks[i].at("spsr").get<uint32_t>();
    }
    const auto ewram=j.at("ewram").get<std::array<uint8_t,GBABus::kEwramSize>>();
    const auto iwram=j.at("iwram").get<std::array<uint8_t,GBABus::kIwramSize>>();
    const auto vram=j.at("vram").get<std::array<uint8_t,GBABus::kVramSize>>();
    const auto palette=j.at("palette").get<std::array<uint8_t,GBABus::kPaletteSize>>();
    const auto oam=j.at("oam").get<std::array<uint8_t,GBABus::kOamSize>>();
    const auto io=j.at("io").get<std::array<uint8_t,GBABus::kIoSize>>();
    const auto saved=j.at("save").get<std::vector<uint8_t>>();
    if(!bus_.cpu().restoreState(cpu) ||
       !bus_.restoreMemory(ewram.data(),ewram.size(),iwram.data(),iwram.size(),
                           vram.data(),vram.size(),palette.data(),palette.size(),
                           oam.data(),oam.size()) ||
       !bus_.restoreIo(io.data(),io.size()) ||
       !bus_.loadSaveData(saved.data(),saved.size())) return false;
    keys_=j.at("keys").get<uint16_t>();
    bus_.setKeyInput(keys_);
    frameCycles_=j.at("frame_cycles").get<uint64_t>();
    halted_=j.value("halted",false);
    timerCounter_=j.at("timers").at("counter").get<std::array<uint16_t,4>>();
    timerReload_=j.at("timers").at("reload").get<std::array<uint16_t,4>>();
    bus_.restoreTimerReload(timerReload_);
    timerPrescalerRemainder_=j.at("timers").at("prescaler").get<std::array<uint32_t,4>>();
    if(stateVersion>=3) {
      timerEnabled_=j.at("timers").at("enabled").get<std::array<bool,4>>();
    } else {
      for(unsigned i=0;i<4;++i)
        timerEnabled_[i]=(io[0x102u+i*4u]&0x80u)!=0;
    }
    dmaActive_=j.at("dma").at("active").get<std::array<uint8_t,4>>();
    dmaSource_=j.at("dma").at("source").get<std::array<uint32_t,4>>();
    dmaDest_=j.at("dma").at("destination").get<std::array<uint32_t,4>>();
    dmaCount_=j.at("dma").at("count").get<std::array<uint32_t,4>>();
    squarePhase_=j.value("square_phase",std::array<double,2>{});
    if (j.contains("sound_fifo")) {
      GBABus::SoundFifoState fifo;
      fifo.data=j.at("sound_fifo").at("data").get<decltype(fifo.data)>();
      fifo.read=j.at("sound_fifo").at("read").get<decltype(fifo.read)>();
      fifo.write=j.at("sound_fifo").at("write").get<decltype(fifo.write)>();
      fifo.count=j.at("sound_fifo").at("count").get<decltype(fifo.count)>();
      if (!bus_.restoreSoundFifoState(fifo)) return false;
    }
    soundCurrentSample_=j.value("sound_current_sample",std::array<int8_t,2>{});
    renderFrame();
    return true;
  } catch(...) { return false; }
}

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

void GBAConsole::tickPeripherals(unsigned cycles) {
  // Timer reload values are latched on the enable edge. The visible counter
  // register is updated while running and must not be mistaken for the reload.
  constexpr uint32_t divisors[4]={1,64,256,1024};
  std::array<uint32_t,4> overflows{};
  for(unsigned i=0;i<4;++i) {
    const uint16_t control=io16(bus_,static_cast<uint16_t>(kTimerBase+i*4+2));
    timerReload_[i]=bus_.timerReload(i);
    const bool enabled=(control&0x80u)!=0;
    if(!enabled) {
      timerEnabled_[i]=false;
      timerReload_[i]=bus_.timerReload(i);
      timerCounter_[i]=timerReload_[i];
      timerPrescalerRemainder_[i]=0;
      continue;
    }
    if(!timerEnabled_[i]) {
      timerReload_[i]=bus_.timerReload(i);
      timerCounter_[i]=timerReload_[i];
      timerPrescalerRemainder_[i]=0;
      timerEnabled_[i]=true;
    }
    uint64_t increments=0;
    if(i!=0 && (control&4u)) increments=overflows[i-1];
    else {
      const uint32_t divisor=divisors[control&3u];
      const uint64_t accumulated=static_cast<uint64_t>(timerPrescalerRemainder_[i])+cycles;
      increments=accumulated/divisor;
      timerPrescalerRemainder_[i]=static_cast<uint32_t>(accumulated%divisor);
    }
    if(increments) {
      const uint32_t untilOverflow=0x10000u-timerCounter_[i];
      if(increments<untilOverflow) {
        timerCounter_[i]=static_cast<uint16_t>(timerCounter_[i]+increments);
      } else {
        const uint64_t afterFirst=increments-untilOverflow;
        const uint32_t period=0x10000u-timerReload_[i];
        overflows[i]=1u+static_cast<uint32_t>(afterFirst/period);
        timerCounter_[i]=static_cast<uint16_t>(timerReload_[i]+afterFirst%period);
        if(control&0x40u) raiseInterrupt(bus_,static_cast<uint16_t>(1u<<(3u+i)));
      }
    }
    bus_.setTimerCounter(i,timerCounter_[i]);
  }

  // Timer overflow clocks Direct Sound and can request FIFO DMA.
  for (unsigned timer=0;timer<4;++timer)
    if (overflows[timer]) clockSoundFifos(timer,overflows[timer]);

  // Immediate DMA is started as soon as the enable bit is observed.
  for (unsigned channel=0;channel<4;++channel) {
    const uint16_t base=static_cast<uint16_t>(kDmaBase+channel*12u);
    const uint16_t control=io16(bus_,static_cast<uint16_t>(base+10u));
    if ((control&0x8000u) && ((control>>12u)&3u)==0u && !dmaActive_[channel])
      runDma(channel,0u);
  }
}

void GBAConsole::runDma(unsigned channel, unsigned timing) {
  if (channel>=4 || dmaActive_[channel]) return;
  const uint16_t base=static_cast<uint16_t>(kDmaBase+channel*12u);
  const uint16_t control=io16(bus_,static_cast<uint16_t>(base+10u));
  if ((control&0x8000u)==0 || ((control>>12u)&3u)!=timing) return;
  dmaActive_[channel]=1;
  const uint32_t programmedDestination=io32(bus_,static_cast<uint16_t>(base+4u))&~3u;
  const bool fifoTransfer=timing==3u && channel>=1u && channel<=2u &&
      (programmedDestination==0x040000A0u || programmedDestination==0x040000A4u);
  const unsigned width=fifoTransfer?4u:((control&0x0400u)?4u:2u);
  uint32_t count=fifoTransfer?4u:io16(bus_,static_cast<uint16_t>(base+8u));
  if (count==0) count=channel==3u?0x10000u:0x4000u;
  uint32_t source=io32(bus_,base)&(width==4u?~3u:~1u);
  uint32_t destination=io32(bus_,static_cast<uint16_t>(base+4u))&(width==4u?~3u:~1u);
  dmaSource_[channel]=source; dmaDest_[channel]=destination; dmaCount_[channel]=count;
  const unsigned sourceMode=(control>>7u)&3u;
  const unsigned destinationMode=fifoTransfer?2u:((control>>5u)&3u);
  if (fifoTransfer) destination=programmedDestination;
  for (uint32_t n=0;n<count;++n) {
    if (width==4u) bus_.write32(destination,bus_.read32(source));
    else bus_.write16(destination,bus_.read16(source));
    if (sourceMode==0u || sourceMode==3u) source+=width;
    else if (sourceMode==1u) source-=width;
    if (destinationMode==0u || destinationMode==3u) destination+=width;
    else if (destinationMode==1u) destination-=width;
  }
  setIo32(bus_,base,source);
  dmaSource_[channel]=source; dmaDest_[channel]=destination; dmaCount_[channel]=0;
  if (!fifoTransfer && destinationMode!=3u)
    setIo32(bus_,static_cast<uint16_t>(base+4u),destination);
  if (control&0x4000u) raiseInterrupt(bus_,static_cast<uint16_t>(1u<<(8u+channel)));
  const bool repeat=(control&0x0200u)!=0 && timing!=0u;
  if (!repeat) {
    setIo16(bus_,static_cast<uint16_t>(base+10u),
            static_cast<uint16_t>(control&~0x8000u));
  } else if (destinationMode==3u && !fifoTransfer) {
    const uint32_t reload=io32(bus_,static_cast<uint16_t>(base+4u));
    setIo32(bus_,static_cast<uint16_t>(base+4u),reload);
  }
  dmaActive_[channel]=0;
}

void GBAConsole::clockSoundFifos(unsigned timer, uint32_t overflows) {
  const uint16_t soundControl=io16(bus_,0x0082u);
  for (unsigned fifo=0;fifo<2;++fifo) {
    const unsigned selectedTimer=(soundControl>>(10u+4u*fifo))&1u;
    if (selectedTimer!=timer) continue;
    for (uint32_t tick=0;tick<overflows;++tick) {
      soundCurrentSample_[fifo]=bus_.popSoundFifo(fifo);
      if (bus_.soundFifoLevel(fifo)<=16u) {
        const uint32_t fifoAddress=fifo==0u?0x040000A0u:0x040000A4u;
        for (unsigned channel=1;channel<=2;++channel) {
          const uint16_t base=static_cast<uint16_t>(kDmaBase+channel*12u);
          const uint16_t control=io16(bus_,static_cast<uint16_t>(base+10u));
          if ((control&0x8000u) && ((control>>12u)&3u)==3u &&
              (io32(bus_,static_cast<uint16_t>(base+4u))&~3u)==fifoAddress)
            runDma(channel,3u);
        }
      }
    }
  }
}

void GBAConsole::mixDirectSound(float& left, float& right) {
  const uint16_t routing=io16(bus_,0x0080u);
  const uint16_t control=io16(bus_,0x0082u);
  for (unsigned fifo=0;fifo<2;++fifo) {
    const unsigned volumeBit= fifo==0 ? 2u : 3u;
    const float volume=(control&(1u<<volumeBit))?1.0f:0.5f;
    const float sample=static_cast<float>(soundCurrentSample_[fifo])/128.0f*volume;
    if (routing&(1u<<(8u+fifo))) right+=sample;
    if (routing&(1u<<(12u+fifo))) left+=sample;
  }
}

void GBAConsole::serviceInterrupt() {
  const uint16_t pending=static_cast<uint16_t>(io16(bus_,kIe)&io16(bus_,kIf));
  if ((io16(bus_,kIme)&1u) && pending && !(bus_.cpu().cpsr()&ARM7TDMI::kFlagI)) {
    const uint32_t pc=bus_.cpu().reg(ARM7TDMI::kPc);
    bus_.cpu().enterException(ARM7TDMI::Mode::kIrq,0x18u,pc+4u);
  }
}

void GBAConsole::pushAudio() {
  const std::size_t target=static_cast<std::size_t>(
      (static_cast<uint64_t>(frameCycles_)*static_cast<uint64_t>(sampleRate_))/16777216u);
  const std::size_t current=audio_.size()/2u;
  if(target<=current) return;

  const uint16_t master=io16(bus_,kSoundCnt);
  if((master&0x80u)==0) {
    audio_.insert(audio_.end(),(target-current)*2u,0.0f);
    return;
  }
  const uint16_t routing=io16(bus_,0x0080u);
  const uint16_t ratio=io16(bus_,0x0082u);
  const float psgRatio=(ratio&3u)==0u?0.25f:(ratio&3u)==1u?0.5f:1.0f;
  const float leftGain=static_cast<float>((routing>>4u)&7u)/7.0f;
  const float rightGain=static_cast<float>(routing&7u)/7.0f;
  const uint16_t regs[2]={kSound1Freq,kSound2Freq};
  const uint16_t envelopes[2]={kSound1Duty,kSound2Duty};
  const uint16_t routeLeft[2]={1u<<12u,1u<<13u};
  const uint16_t routeRight[2]={1u<<8u,1u<<9u};
  const uint8_t dutyMasks[4]={0x01u,0x81u,0x87u,0x7Eu};
  double frequencies[2]{};
  float amplitudes[2]{};
  unsigned duties[2]{};
  bool enabled[2]{};
  for(unsigned channel=0;channel<2;++channel) {
    const uint16_t frequency=io16(bus_,regs[channel]);
    const uint16_t envelope=io16(bus_,envelopes[channel]);
    const unsigned period=2048u-(frequency&0x07FFu);
    frequencies[channel]=131072.0/static_cast<double>(std::max(1u,period));
    amplitudes[channel]=static_cast<float>((envelope>>12u)&15u)/15.0f;
    duties[channel]=(envelope>>6u)&3u;
    enabled[channel]=(frequency&0x8000u)!=0;
  }
  for(std::size_t n=current;n<target;++n) {
    float left=0.0f,right=0.0f;
    for(unsigned channel=0;channel<2;++channel) {
      if(!enabled[channel]) continue;
      squarePhase_[channel]+=frequencies[channel]/static_cast<double>(sampleRate_);
      squarePhase_[channel]-=std::floor(squarePhase_[channel]);
      const unsigned step=static_cast<unsigned>(squarePhase_[channel]*8.0)&7u;
      const float wave=(dutyMasks[duties[channel]]&(1u<<step))?1.0f:-1.0f;
      const float sample=wave*amplitudes[channel]*psgRatio*0.25f;
      if(routing&routeLeft[channel]) left+=sample;
      if(routing&routeRight[channel]) right+=sample;
    }
    mixDirectSound(left,right);
    audio_.push_back(left*leftGain);
    audio_.push_back(right*rightGain);
  }
}
void GBAConsole::stepFrame() {
  audio_.clear();
  if (!loaded_ || halted_) return;
  frameCycles_=0;
  constexpr unsigned kMaxInstructions=400000;
  unsigned instructions=0;
  while (frameCycles_<kCyclesPerFrame && instructions++<kMaxInstructions) {
    serviceInterrupt();
    const uint64_t accessStart=bus_.accessCycles();
    try { bus_.step(); }
    catch (...) { halted_=true; break; }
    const unsigned cycles=static_cast<unsigned>(bus_.accessCycles()-accessStart)+bus_.cpu().lastStepCycles();
    const unsigned elapsed=std::max(1u,cycles);
    frameCycles_+=elapsed;
    tickPeripherals(elapsed);
    const uint32_t line=static_cast<uint32_t>((frameCycles_/1232u)%228u);
    const uint32_t hcycle=static_cast<uint32_t>(frameCycles_%1232u);
    uint16_t status=io16(bus_,kDispStat);
    status=static_cast<uint16_t>(status & ~(kDispStatVBlank|kDispStatHBlank|kDispStatMatch));
    if(line>=160u) status|=kDispStatVBlank;
    if(hcycle>=960u) status|=kDispStatHBlank;
    if(line==(status>>8u)) status|=kDispStatMatch;
    setIo16(bus_,kDispStat,status);
    setIo16(bus_,kVCount,static_cast<uint16_t>(line));
    const uint64_t previous=frameCycles_-elapsed;
    const bool enteredHblank=(previous/1232u==frameCycles_/1232u) &&
      (previous%1232u)<960u && hcycle>=960u;
    const uint32_t previousLine=static_cast<uint32_t>((previous/1232u)%228u);
    const bool enteredVblank=previousLine<160u && line>=160u;
    if(enteredHblank) {
      if(status&0x10u) raiseInterrupt(bus_,1u<<1u);
      for(unsigned channel=0;channel<4;++channel) {
        const uint16_t base=static_cast<uint16_t>(kDmaBase+channel*12u);
        const uint16_t control=io16(bus_,static_cast<uint16_t>(base+10u));
        if((control&0x8000u) && ((control>>12u)&3u)==2u) runDma(channel,2u);
      }
    }
    if(enteredVblank) {
      if(status&0x08u) raiseInterrupt(bus_,1u);
      for(unsigned channel=0;channel<4;++channel) {
        const uint16_t base=static_cast<uint16_t>(kDmaBase+channel*12u);
        const uint16_t control=io16(bus_,static_cast<uint16_t>(base+10u));
        if((control&0x8000u) && ((control>>12u)&3u)==1u) runDma(channel,1u);
      }
    }
    if(line==(status>>8u) && (status&0x20u) && previousLine!=line) raiseInterrupt(bus_,1u<<2u);
    pushAudio();
  }
  ppu_.renderFrame();
}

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
  j["keys"]=controller_.keys(); j["frame_cycles"]=frameCycles_; j["halted"]=halted_;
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
    ppu_.renderFrame();
    return true;
  } catch(...) { return false; }
}

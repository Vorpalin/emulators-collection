#include "emulators/console/game_boy_advance/GBAConsole.hh"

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
  framebuffer_.fill(0);
  for (std::size_t i=3;i<framebuffer_.size();i+=4) framebuffer_[i]=0xFF;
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
  keys_=0x03FF;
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
  bus_.setKeyInput(keys_);
  renderFrame();
}

void GBAConsole::setAudioSampleRate(int hz) {
  if (hz >= 8000 && hz <= 192000) sampleRate_=hz;
}

void GBAConsole::setKey(int key, bool pressed) {
  if (key < 0 || key > 9) return;
  const uint16_t bit=static_cast<uint16_t>(1u << key);
  if (pressed) keys_ &= static_cast<uint16_t>(~bit);
  else keys_ |= bit;
  bus_.setKeyInput(keys_);
  const uint16_t keyControl=io16(bus_,0x0132);
  const uint16_t selected=static_cast<uint16_t>(keyControl&0x03FFu);
  const uint16_t active=static_cast<uint16_t>((~keys_)&selected);
  const bool condition=(keyControl&0x8000u)?(selected!=0u && active==selected):(active!=0u);
  if ((keyControl&0x4000u) && condition) raiseInterrupt(bus_,0x1000u);
}

uint8_t GBAConsole::expand5(uint16_t value) {
  const uint8_t v=static_cast<uint8_t>(value & 31u);
  return static_cast<uint8_t>((v<<3u)|(v>>2u));
}

uint16_t GBAConsole::applyColorEffects(uint16_t color, unsigned layer,
                                       std::size_t pixel, bool semiTransparent) const {
  if (pixel >= pixelColor_.size()) return color;
  const auto& io = bus_.io();
  const auto readIo16 = [&io](std::size_t offset) {
    return static_cast<uint16_t>(io[offset] |
                                 (static_cast<uint16_t>(io[offset + 1u]) << 8u));
  };
  const uint16_t control = readIo16(0x0050);
  const unsigned effect = (control >> 6u) & 3u;
  const uint16_t firstTargets = static_cast<uint16_t>(control & 0x003Fu);
  const uint16_t secondTargets = static_cast<uint16_t>((control >> 8u) & 0x003Fu);
  const unsigned layerBit = layer < 6u ? layer : 5u;
  const unsigned backdropLayer =
      pixelLayer_[pixel] < 6u ? pixelLayer_[pixel] : 5u;
  const bool firstTarget = (firstTargets & (1u << layerBit)) != 0;
  const bool secondTarget = (secondTargets & (1u << backdropLayer)) != 0;

  // Semi-transparent OBJ pixels force alpha blending when the underlying
  // pixel is selected as a second target. Otherwise they are drawn normally.
  if (semiTransparent && !secondTarget) return color;
  const bool blend = secondTarget &&
                     (semiTransparent || (effect == 1u && firstTarget));
  if (blend) {
    const uint16_t alpha = readIo16(0x0052);
    const unsigned eva = std::min<unsigned>(alpha & 31u, 16u);
    const unsigned evb = std::min<unsigned>((alpha >> 8u) & 31u, 16u);
    const uint16_t backdrop = pixelColor_[pixel];
    uint16_t result = 0;
    for (unsigned shift : {0u, 5u, 10u}) {
      const unsigned a = (color >> shift) & 31u;
      const unsigned b = (backdrop >> shift) & 31u;
      const unsigned mixed = std::min<unsigned>(31u, (a * eva + b * evb) / 16u);
      result |= static_cast<uint16_t>(mixed << shift);
    }
    return result;
  }
  if (!firstTarget || (effect != 2u && effect != 3u)) return color;
  const unsigned amount = std::min<unsigned>(readIo16(0x0054) & 31u, 16u);
  uint16_t result = 0;
  for (unsigned shift : {0u, 5u, 10u}) {
    const unsigned component = (color >> shift) & 31u;
    const unsigned adjusted = effect == 2u
        ? component + ((31u - component) * amount) / 16u
        : component - (component * amount) / 16u;
    result |= static_cast<uint16_t>(adjusted << shift);
  }
  return result;
}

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
  dmaSource_[channel]=source; dmaDest_[channel]=destination; dmaCount_[channel]=count;
  uint32_t destination=io32(bus_,static_cast<uint16_t>(base+4u))&(width==4u?~3u:~1u);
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
  renderFrame();
}

void GBAConsole::renderBitmapMode(unsigned mode) {
  const uint16_t control=io16(bus_,kDispCnt);
  const unsigned page=(control&0x10u)?0xA000u:0u;
  const unsigned priority=io16(bus_,0x000Cu)&3u;
  const auto& vram=bus_.vram();
  const auto& palette=bus_.paletteRam();
  for (unsigned y=0;y<kHeight;++y) for (unsigned x=0;x<kWidth;++x) {
    const std::size_t pixel=static_cast<std::size_t>(y)*kWidth+x;
    // Bitmap modes use BG2. A disabled BG2 or a window that masks BG2
    // leaves the backdrop/underlying layers visible at this pixel.
    if ((control&0x0400u)==0 || (pixelWindow_[pixel]&0x04u)==0) continue;
    uint16_t color=0;
    bool present=true;
    if (mode==3) {
      const std::size_t p=pixel*2u;
      color=static_cast<uint16_t>(vram[p]|(uint16_t{vram[p+1u]}<<8u));
    } else if (mode==4) {
      const std::size_t p=page+pixel;
      const uint8_t index=vram[p];
      color=static_cast<uint16_t>(palette[index*2u]|
                                  (uint16_t{palette[index*2u+1u]}<<8u));
    } else if (x<160u && y<128u) {
      const std::size_t p=page+(static_cast<std::size_t>(y)*160u+x)*2u;
      color=static_cast<uint16_t>(vram[p]|(uint16_t{vram[p+1u]}<<8u));
    } else {
      present=false;
    }
    if (!present) continue;
    color=applyColorEffects(color,2u,pixel);
    pixelColor_[pixel]=color;
    pixelLayer_[pixel]=2u;
    pixelPriority_[pixel]=static_cast<uint8_t>(priority);
    const std::size_t out=pixel*4u;
    framebuffer_[out]=expand5(color);
    framebuffer_[out+1u]=expand5(color>>5u);
    framebuffer_[out+2u]=expand5(color>>10u);
    framebuffer_[out+3u]=0xFF;
  }
}

void GBAConsole::buildWindowMask() {
  const uint16_t display=io16(bus_,kDispCnt);
  const uint16_t win0h=io16(bus_,0x0040u),win1h=io16(bus_,0x0042u);
  const uint16_t win0v=io16(bus_,0x0044u),win1v=io16(bus_,0x0046u);
  const uint16_t winIn=io16(bus_,0x0048u),winOut=io16(bus_,0x004Au);
  const auto inside=[](unsigned value,unsigned start,unsigned finish) {
    return start<=finish?(value>=start&&value<finish):(value>=start||value<finish);
  };
  const bool win0=(display&0x2000u)!=0,win1=(display&0x4000u)!=0;
  for(unsigned y=0;y<kHeight;++y) for(unsigned x=0;x<kWidth;++x) {
    uint8_t mask=0x3Fu;
    if(win0 && inside(x,win0h>>8u,win0h&0xFFu) && inside(y,win0v>>8u,win0v&0xFFu))
      mask=static_cast<uint8_t>(winIn&0x3Fu);
    else if(win1 && inside(x,win1h>>8u,win1h&0xFFu) && inside(y,win1v>>8u,win1v&0xFFu))
      mask=static_cast<uint8_t>((winIn>>8u)&0x3Fu);
    else if(display&0xE000u) mask=static_cast<uint8_t>(winOut&0x3Fu);
    pixelWindow_[static_cast<std::size_t>(y)*kWidth+x]=mask;
  }
  // OBJ-window pixels replace the outside mask, but never override WIN0/WIN1.
  if((display&0x9000u)!=0x9000u) return;
  const auto& oam=bus_.oam();
  const auto& vram=bus_.vram();
  constexpr unsigned dims[3][4][2]={
    {{8,8},{16,16},{32,32},{64,64}},
    {{16,8},{32,8},{32,16},{64,32}},
    {{8,16},{8,32},{16,32},{32,64}}
  };
  const uint8_t objMask=static_cast<uint8_t>((winOut>>8u)&0x3Fu);
  const bool oneDimensional=(display&0x40u)!=0;
  const auto readOam16=[&oam](std::size_t offset) {
    return static_cast<int16_t>(oam[offset]|(uint16_t{oam[offset+1u]}<<8u));
  };
  for(unsigned object=0;object<128;++object) {
    const std::size_t base=static_cast<std::size_t>(object)*8u;
    const uint16_t a0=static_cast<uint16_t>(oam[base]|(uint16_t{oam[base+1u]}<<8u));
    const uint16_t a1=static_cast<uint16_t>(oam[base+2u]|(uint16_t{oam[base+3u]}<<8u));
    const uint16_t a2=static_cast<uint16_t>(oam[base+4u]|(uint16_t{oam[base+5u]}<<8u));
    if(((a0>>10u)&3u)!=2u || (a0>>14u)==3u) continue;
    const bool affine=(a0&0x0100u)!=0;
    if(!affine && (a0&0x0200u)!=0) continue;
    const unsigned shape=a0>>14u,size=(a1>>14u)&3u;
    const unsigned width=dims[shape][size][0],height=dims[shape][size][1];
    const bool doubleSize=affine && (a0&0x0200u)!=0;
    const unsigned drawWidth=doubleSize?width*2u:width;
    const unsigned drawHeight=doubleSize?height*2u:height;
    int originX=a1&0x01FFu,originY=a0&0x00FFu;
    if(originX>=256) originX-=512;
    if(originY>=160) originY-=256;
    const bool color256=(a0&0x2000u)!=0;
    const unsigned tileBase=color256?((a2&0x03FFu)&~1u):(a2&0x03FFu);
    const unsigned paletteBank=(a2>>12u)&15u;
    const bool hflip=!affine && (a1&0x1000u)!=0;
    const bool vflip=!affine && (a1&0x2000u)!=0;
    const unsigned matrixIndex=(a1>>9u)&31u;
    const std::size_t matrixBase=static_cast<std::size_t>(matrixIndex)*32u;
    const int pa=affine?readOam16(matrixBase+6u):0x100;
    const int pb=affine?readOam16(matrixBase+14u):0;
    const int pc=affine?readOam16(matrixBase+22u):0;
    const int pd=affine?readOam16(matrixBase+30u):0x100;
    for(unsigned dy=0;dy<drawHeight;++dy) {
      const int y=originY+static_cast<int>(dy);
      if(y<0||y>=kHeight) continue;
      for(unsigned dx=0;dx<drawWidth;++dx) {
        const int x=originX+static_cast<int>(dx);
        if(x<0||x>=kWidth) continue;
        int sourceX=0,sourceY=0;
        if(affine) {
          sourceX=((pa*(static_cast<int>(dx)-static_cast<int>(drawWidth/2u))+
                    pb*(static_cast<int>(dy)-static_cast<int>(drawHeight/2u)))>>8)+
                  static_cast<int>(width/2u);
          sourceY=((pc*(static_cast<int>(dx)-static_cast<int>(drawWidth/2u))+
                    pd*(static_cast<int>(dy)-static_cast<int>(drawHeight/2u)))>>8)+
                  static_cast<int>(height/2u);
          if(sourceX<0||sourceY<0||sourceX>=static_cast<int>(width)||
             sourceY>=static_cast<int>(height)) continue;
        } else {
          sourceX=hflip?static_cast<int>(width-1u-dx):static_cast<int>(dx);
          sourceY=vflip?static_cast<int>(height-1u-dy):static_cast<int>(dy);
        }
        const unsigned sx=static_cast<unsigned>(sourceX);
        const unsigned sy=static_cast<unsigned>(sourceY);
        const unsigned tilesPerRow=oneDimensional?width/8u:32u;
        const unsigned tile=tileBase+(sy/8u)*tilesPerRow+(sx/8u)*(color256?2u:1u);
        const std::size_t tileOffset=0x10000u+
            (static_cast<std::size_t>(tile)*32u%0x8000u);
        uint8_t index=0;
        if(color256) {
          index=vram[(tileOffset+(sy&7u)*8u+(sx&7u))%vram.size()];
        } else {
          const uint8_t packed=vram[(tileOffset+(sy&7u)*4u+(sx&7u)/2u)%vram.size()];
          index=static_cast<uint8_t>(((sx&1u)?packed>>4u:packed)&15u);
          if(index) index=static_cast<uint8_t>(index+paletteBank*16u);
        }
        if(index==0) continue;
        const unsigned ux=static_cast<unsigned>(x),uy=static_cast<unsigned>(y);
        const bool covered0=win0&&inside(ux,win0h>>8u,win0h&0xFFu)&&
                            inside(uy,win0v>>8u,win0v&0xFFu);
        const bool covered1=win1&&inside(ux,win1h>>8u,win1h&0xFFu)&&
                            inside(uy,win1v>>8u,win1v&0xFFu);
        if(!covered0&&!covered1)
          pixelWindow_[static_cast<std::size_t>(y)*kWidth+ux]=objMask;
      }
    }
  }
}
void GBAConsole::renderBackgrounds(unsigned mode) {
  const uint16_t display=io16(bus_,kDispCnt);
  const auto& vram=bus_.vram();
  const auto& palette=bus_.paletteRam();
  const uint16_t backdrop=static_cast<uint16_t>(palette[0]|
      (uint16_t{palette[1]}<<8u));
  for(std::size_t pixel=0;pixel<kWidth*kHeight;++pixel) {
    const std::size_t out=pixel*4u;
    pixelColor_[pixel]=backdrop; pixelLayer_[pixel]=5u;
    framebuffer_[out]=expand5(backdrop);
    framebuffer_[out+1]=expand5(backdrop>>5u);
    framebuffer_[out+2]=expand5(backdrop>>10u);
    framebuffer_[out+3]=0xFF;
    pixelPriority_[pixel]=4u;
  }

  // Draw lowest-priority backgrounds first. At equal priority, BG0 is in
  // front of BG1, BG2 and BG3, so descending layer order is intentional.
  for(int priority=3;priority>=0;--priority) {
    for(int layer=3;layer>=0;--layer) {
      if((display&(1u<<(8u+static_cast<unsigned>(layer))))==0) continue;
      if((mode==1 && layer==3) || (mode==2 && layer<2)) continue;
      const bool affine=(mode==1 && layer==2) || (mode==2 && layer>=2);
      const uint16_t control=io16(bus_,static_cast<uint16_t>(0x0008u+layer*2u));
      if((control&3u)!=static_cast<unsigned>(priority)) continue;
      const unsigned charBase=((control>>2u)&3u)*0x4000u;
      const unsigned screenBase=((control>>8u)&31u)*0x800u;
      const bool color256=(control&0x80u)!=0;
      const unsigned size=(control>>14u)&3u;
      const unsigned width=affine?(128u<<size):(256u<<((size&1u)?1u:0u));
      const unsigned height=affine?(128u<<size):(256u<<((size&2u)?1u:0u));
      const bool mosaic=(control&0x40u)!=0;
      const unsigned mosaicX=mosaic?((io16(bus_,0x004Cu)&15u)+1u):1u;
      const unsigned mosaicY=mosaic?(((io16(bus_,0x004Cu)>>4u)&15u)+1u):1u;
      int pa=0x100, pb=0, pc=0, pd=0x100;
      int refX=0,refY=0;
      if(affine) {
        const uint16_t matrixBase=static_cast<uint16_t>(0x0020u+(layer-2u)*0x10u);
        pa=static_cast<int16_t>(io16(bus_,matrixBase));
        pb=static_cast<int16_t>(io16(bus_,matrixBase+2u));
        pc=static_cast<int16_t>(io16(bus_,matrixBase+4u));
        pd=static_cast<int16_t>(io16(bus_,matrixBase+6u));
        const auto signed28=[this](uint16_t offset) {
          uint32_t value=io32(bus_,offset)&0x0FFFFFFFu;
          if(value&0x08000000u) value|=0xF0000000u;
          return static_cast<int32_t>(value);
        };
        refX=signed28(static_cast<uint16_t>(matrixBase+8u));
        refY=signed28(static_cast<uint16_t>(matrixBase+12u));
      }
      const unsigned scrollX=affine?0u:io16(bus_,static_cast<uint16_t>(0x0010u+layer*4u))&0x1FFu;
      const unsigned scrollY=affine?0u:io16(bus_,static_cast<uint16_t>(0x0012u+layer*4u))&0x1FFu;
      const bool wrap=(control&0x2000u)!=0;
      for(unsigned y=0;y<kHeight;++y) for(unsigned x=0;x<kWidth;++x) {
        unsigned sx=0,sy=0;
        if(affine) {
          const unsigned sampleX=mosaic?(x/mosaicX)*mosaicX:x;
          const unsigned sampleY=mosaic?(y/mosaicY)*mosaicY:y;
          const int mx=(refX+pa*static_cast<int>(sampleX)+pb*static_cast<int>(sampleY))>>8;
          const int my=(refY+pc*static_cast<int>(sampleX)+pd*static_cast<int>(sampleY))>>8;
          if(!wrap && (mx<0||my<0||mx>=static_cast<int>(width)||my>=static_cast<int>(height))) continue;
          sx=static_cast<unsigned>((mx%static_cast<int>(width)+static_cast<int>(width))%
                                   static_cast<int>(width));
          sy=static_cast<unsigned>((my%static_cast<int>(height)+static_cast<int>(height))%
                                   static_cast<int>(height));
        } else {
          sx=(x+scrollX)%width;
          sy=(y+scrollY)%height;
          if(mosaic) {
            sx=(sx/mosaicX)*mosaicX;
            sy=(sy/mosaicY)*mosaicY;
          }
        }
        uint8_t index=0;
        if(affine) {
          const unsigned tileX=sx/8u,tileY=sy/8u;
          const unsigned tilesPerRow=width/8u;
          const std::size_t map=screenBase+tileY*tilesPerRow+tileX;
          const unsigned tile=vram[map%vram.size()];
          const std::size_t tileOffset=charBase+tile*64u+(sy&7u)*8u+(sx&7u);
          index=vram[tileOffset%vram.size()];
        } else {
          const unsigned tx=sx/8u,ty=sy/8u;
          const unsigned blockX=tx/32u,blockY=ty/32u;
          const unsigned block=(width==512u?blockX:0u)+(height==512u?blockY*(width/256u):0u);
          const std::size_t map=screenBase+block*0x800u+((ty%32u)*32u+(tx%32u))*2u;
          const uint16_t entry=static_cast<uint16_t>(vram[map%vram.size()]|
              (uint16_t{vram[(map+1u)%vram.size()]}<<8u));
          unsigned px=sx&7u,py=sy&7u;
          if(entry&0x400u) px=7u-px;
          if(entry&0x800u) py=7u-py;
          const unsigned tile=entry&0x3FFu;
          const std::size_t tileOffset=charBase+tile*32u;
          if(color256) index=vram[(tileOffset+py*8u+px)%vram.size()];
          else {
            const uint8_t packed=vram[(tileOffset+py*4u+px/2u)%vram.size()];
            index=static_cast<uint8_t>((px&1u)?packed>>4u:packed&15u);
            if(index) index=static_cast<uint8_t>(index+((entry>>12u)&15u)*16u);
          }
        }
        if(index==0) continue;
        const std::size_t paletteOffset=static_cast<std::size_t>(index)*2u;
        uint16_t color=static_cast<uint16_t>(palette[paletteOffset]|
            (uint16_t{palette[paletteOffset+1u]}<<8u));
        const std::size_t pixel=static_cast<std::size_t>(y)*kWidth+x;
        if((pixelWindow_[pixel]&(1u<<static_cast<unsigned>(layer)))==0) continue;
        color=applyColorEffects(color,static_cast<unsigned>(layer),pixel);
        pixelColor_[pixel]=color; pixelLayer_[pixel]=static_cast<uint8_t>(layer);
        const std::size_t out=pixel*4u;
        framebuffer_[out]=expand5(color);
        framebuffer_[out+1]=expand5(color>>5u);
        framebuffer_[out+2]=expand5(color>>10u);
        pixelPriority_[pixel]=static_cast<uint8_t>(priority);
      }
    }
  }
}
void GBAConsole::renderSprites() {
  if ((io16(bus_,kDispCnt)&0x1000u)==0) return;
  const auto& vram=bus_.vram();
  const auto& palette=bus_.paletteRam();
  const auto& oam=bus_.oam();
  const bool oneDimensional=(io16(bus_,kDispCnt)&0x40u)!=0;
  constexpr unsigned dimensions[3][4][2]={
    {{8,8},{16,16},{32,32},{64,64}},
    {{16,8},{32,8},{32,16},{64,32}},
    {{8,16},{8,32},{16,32},{32,64}}
  };
  // Lower numeric OBJ priority wins; reverse OAM order keeps lower indices
  // in front when priorities are equal.
  for(int priority=3;priority>=0;--priority) {
    for(int object=127;object>=0;--object) {
      const std::size_t base=static_cast<std::size_t>(object)*8u;
      const uint16_t a0=static_cast<uint16_t>(oam[base]|(uint16_t{oam[base+1]}<<8u));
      const uint16_t a1=static_cast<uint16_t>(oam[base+2]|(uint16_t{oam[base+3]}<<8u));
      const uint16_t a2=static_cast<uint16_t>(oam[base+4]|(uint16_t{oam[base+5]}<<8u));
      const unsigned shape=a0>>14u, size=(a1>>14u)&3u;
      const bool affine=(a0&0x0100u)!=0;
      const unsigned objectMode=(a0>>10u)&3u;
      if(shape==3u || objectMode>=2u || (!affine && (a0&0x0200u)!=0u)) continue;
      const unsigned width=dimensions[shape][size][0],height=dimensions[shape][size][1];
      const bool doubleSize=affine && (a0&0x0200u)!=0u;
      const unsigned drawWidth=doubleSize?width*2u:width;
      const unsigned drawHeight=doubleSize?height*2u:height;
      if(((a2>>10u)&3u)!=static_cast<unsigned>(priority)) continue;
      const bool color256=(a0&0x2000u)!=0;
      const bool mosaic=(a0&0x1000u)!=0;
      const uint16_t mosaicControl=io16(bus_,0x004Cu);
      const unsigned mosaicX=mosaic?(((mosaicControl>>8u)&15u)+1u):1u;
      const unsigned mosaicY=mosaic?(((mosaicControl>>12u)&15u)+1u):1u;
      const unsigned tileBase=color256?((a2&0x03FFu)&~1u):(a2&0x03FFu);
      const unsigned paletteBank=(a2>>12u)&15u;
      int originX=a1&0x01FFu,originY=a0&0x00FFu;
      if(originX>=256) originX-=512;
      if(originY>=160) originY-=256;
      const bool hflip=!affine && (a1&0x1000u)!=0;
      const bool vflip=!affine && (a1&0x2000u)!=0;
      const unsigned matrixIndex=(a1>>9u)&31u;
      const std::size_t matrixBase=static_cast<std::size_t>(matrixIndex)*32u;
      const auto readOam16=[&oam](std::size_t offset) {
        return static_cast<int16_t>(oam[offset]|(uint16_t{oam[offset+1u]}<<8u));
      };
      const int pa=affine?readOam16(matrixBase+6u):0x100;
      const int pb=affine?readOam16(matrixBase+14u):0;
      const int pc=affine?readOam16(matrixBase+22u):0;
      const int pd=affine?readOam16(matrixBase+30u):0x100;
      for(unsigned dy=0;dy<drawHeight;++dy) {
        const int y=originY+static_cast<int>(dy);
        if(y<0||y>=kHeight) continue;
        for(unsigned dx=0;dx<drawWidth;++dx) {
          const int x=originX+static_cast<int>(dx);
          if(x<0||x>=kWidth) continue;
          const unsigned sampleDx=mosaic?(dx/mosaicX)*mosaicX:dx;
          const unsigned sampleDy=mosaic?(dy/mosaicY)*mosaicY:dy;
          int sourceX=0,sourceY=0;
          if(affine) {
            sourceX=((pa*(static_cast<int>(sampleDx)-static_cast<int>(drawWidth/2u))+
                      pb*(static_cast<int>(sampleDy)-static_cast<int>(drawHeight/2u)))>>8)+
                    static_cast<int>(width/2u);
            sourceY=((pc*(static_cast<int>(sampleDx)-static_cast<int>(drawWidth/2u))+
                      pd*(static_cast<int>(sampleDy)-static_cast<int>(drawHeight/2u)))>>8)+
                    static_cast<int>(height/2u);
            if(sourceX<0||sourceY<0||sourceX>=static_cast<int>(width)||
               sourceY>=static_cast<int>(height)) continue;
          } else {
            sourceX=hflip?static_cast<int>(width-1u-sampleDx):static_cast<int>(sampleDx);
            sourceY=vflip?static_cast<int>(height-1u-sampleDy):static_cast<int>(sampleDy);
          }
          const unsigned px=static_cast<unsigned>(sourceX);
          const unsigned py=static_cast<unsigned>(sourceY);
          const unsigned tileX=px/8u,tileY=py/8u;
          const unsigned tilesPerRow=oneDimensional?width/8u:32u;
          const unsigned tile=tileBase+(tileY*tilesPerRow+tileX)*(color256?2u:1u);
          const std::size_t tileOffset=0x10000u+(static_cast<std::size_t>(tile)*32u%0x8000u);
          uint8_t index=0;
          if(color256) index=vram[(tileOffset+(py&7u)*8u+(px&7u))%vram.size()];
          else {
            const uint8_t packed=vram[(tileOffset+(py&7u)*4u+(px&7u)/2u)%vram.size()];
            index=static_cast<uint8_t>(((px&1u)?packed>>4u:packed)&15u);
            if(index) index=static_cast<uint8_t>(index+paletteBank*16u);
          }
          if(index==0) continue;
          const std::size_t pixel=static_cast<std::size_t>(y)*kWidth+static_cast<std::size_t>(x);
          if((pixelWindow_[pixel]&0x10u)==0 || priority>pixelPriority_[pixel]) continue;
          const uint16_t rawColor=static_cast<uint16_t>(palette[0x200u+index*2u]|
              (uint16_t{palette[0x201u+index*2u]}<<8u));
          const uint16_t color=applyColorEffects(rawColor,4u,pixel,objectMode==1u);
          pixelPriority_[pixel]=static_cast<uint8_t>(priority);
          pixelColor_[pixel]=color; pixelLayer_[pixel]=4u;
          const std::size_t out=(static_cast<std::size_t>(y)*kWidth+
                                 static_cast<std::size_t>(x))*4u;
          framebuffer_[out]=expand5(color);
          framebuffer_[out+1]=expand5(color>>5u);
          framebuffer_[out+2]=expand5(color>>10u);
          framebuffer_[out+3]=0xFF;
        }
      }
    }
  }
}

void GBAConsole::renderFrame() {
  buildWindowMask();
  pixelPriority_.fill(4u);
  const unsigned mode=io16(bus_,kDispCnt)&7u;
  if(mode==3||mode==4||mode==5) {
    const uint16_t backdrop=static_cast<uint16_t>(bus_.paletteRam()[0]|
        (uint16_t{bus_.paletteRam()[1]}<<8u));
    for(std::size_t pixel=0;pixel<kWidth*kHeight;++pixel) {
      const std::size_t out=pixel*4u;
      pixelColor_[pixel]=backdrop; pixelLayer_[pixel]=5u;
      framebuffer_[out]=expand5(backdrop);
      framebuffer_[out+1u]=expand5(backdrop>>5u);
      framebuffer_[out+2u]=expand5(backdrop>>10u);
      framebuffer_[out+3u]=0xFF;
      pixelPriority_[pixel]=4u;
    }
    renderBitmapMode(mode);
  }
  else if(mode<=2) renderBackgrounds(mode);
  else {
    for(std::size_t i=0;i<framebuffer_.size();i+=4) {
      framebuffer_[i]=framebuffer_[i+1]=framebuffer_[i+2]=0;
      framebuffer_[i+3]=0xFF;
    }
  }
  renderSprites();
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

#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <vector>
#include "emulators/bus/gba_bus/GBABus.hh"
class GBAAPU { public: void reset(){squarePhase_.fill(0.0);soundCurrentSample_.fill(0);} void clockFifos(GBABus&,unsigned,uint32_t,const std::function<void(unsigned)>&); void pushAudio(GBABus&,int,uint64_t,std::vector<float>&); private: void mixDirectSound(GBABus&,float&,float&); std::array<double,2> squarePhase_{}; std::array<int8_t,2> soundCurrentSample_{}; };

#include <cassert>
#include <cstdint>

#include "emulators/console/nds/NDSConsole.hh"
#include "emulators/rtc/nds_rtc/NDSRTC.hh"

namespace {

constexpr uint8_t kSelected = 0x64u;  // CS high, all lines driven by the DS.

void sendBit(NDSRTC& rtc, bool bit) {
  const uint8_t data = static_cast<uint8_t>(kSelected | 0x10u | (bit ? 1 : 0));
  rtc.write(data);
  rtc.write(data | 0x02u);
}

void begin(NDSRTC& rtc, uint8_t command) {
  rtc.write(0x62u);
  rtc.write(0x66u);
  for (int i = 7; i >= 0; --i) sendBit(rtc, ((command >> i) & 1) != 0);
}

uint8_t receive(NDSRTC& rtc) {
  uint8_t value = 0;
  for (unsigned i = 0; i < 8u; ++i) {
    rtc.write(kSelected);
    value = static_cast<uint8_t>(value | (rtc.read() & 1u) << i);
    rtc.write(kSelected | 0x02u);
  }
  return value;
}

}  // namespace

int main() {
  NDSRTC rtc;
  rtc.setClock([] { return NDSRTC::DateTime{27, 1, 2, 6, 15, 4, 59}; });

  begin(rtc, 0x65u);  // Read date and time.
  assert(receive(rtc) == 0x27u);
  assert(receive(rtc) == 0x01u);
  assert(receive(rtc) == 0x02u);
  assert(receive(rtc) == 0x06u);
  assert(receive(rtc) == 0x55u);  // 15h in 24-hour mode, PM flag set.
  assert(receive(rtc) == 0x04u);
  assert(receive(rtc) == 0x59u);

  begin(rtc, 0x60u);  // Write status 1: 12-hour mode.
  for (unsigned i = 0; i < 8u; ++i) sendBit(rtc, false);
  begin(rtc, 0x67u);              // Read time.
  assert(receive(rtc) == 0x43u);  // 3 PM.

  // A command sent LSB first is recognised from its fixed code.
  begin(rtc, 0xC6u);  // Bit-reversed 0x63: read status 2.
  assert(receive(rtc) == 0x00u);
  return 0;
}

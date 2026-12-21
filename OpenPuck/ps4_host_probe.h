#pragma once
#include <stdint.h>

namespace ps4host {
// Conservative fingerprint of the observed PS4 USB enumeration, not an OS ID.
// Unknown or divergent hosts stay on the original DS4 personality.
class Probe {
 uint8_t step = 0;
 bool rejected = false;
 public:
 void reset() { step = 0; rejected = false; }
 void reject() { rejected = true; }
 bool matched() const { return !rejected && step == 10; }
 void setup(uint8_t type, uint8_t request, uint16_t value,
            uint16_t index, uint16_t length) {
  if (rejected || matched()) return;
  // String reads vary with serial presence and do not identify a host.
  if (type == 0x80 && request == 6 && (value >> 8) == 3) return;
  bool ok = false;
  switch (step) {
  case 0: ok = type == 0 && request == 5 && value > 0 && value <= 127 && !index && !length; break;
  case 1: ok = type == 0x80 && request == 6 && value == 0x100 && !index && length == 8; break;
  case 2: ok = type == 0x80 && request == 6 && value == 0x100 && !index && length == 18; break;
  case 3: ok = type == 0x80 && request == 6 && value == 0x200 && !index && length == 9; break;
  case 4: ok = type == 0x80 && request == 6 && value == 0x200 && !index && length == 41; break;
  case 5: ok = type == 0 && request == 9 && value == 1 && !index && !length; break;
  case 6: ok = type == 0x81 && request == 6 && value == 0x2200 && !index && length == 162; break;
  case 7: ok = type == 0x21 && request == 0x0a && !value && !index && !length; break;
  case 8: ok = type == 0xa1 && request == 1 && value == 0x302 && !index && length == 37; break;
  case 9: ok = type == 0xa1 && request == 1 && value == 0x3a3 && !index && length == 49; break;
  }
  if (ok) ++step; else rejected = true;
 }
};
// One watchdog handoff, never persisted to flash. Separate from pairing magic.
constexpr uint32_t console = 0x50533443u;
constexpr uint32_t consoleManual = 0x5053344du;
inline bool isConsole(uint32_t a, uint32_t b, bool watchdogReset) {
 return watchdogReset && (a == console || a == consoleManual) && b == ~a;
}
inline void arm(volatile uint32_t &a, volatile uint32_t &b, bool manual) {
 a = manual ? consoleManual : console;
 b = ~a;
}
}

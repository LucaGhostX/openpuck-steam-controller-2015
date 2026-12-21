#pragma once
#include <stdint.h>

namespace battery {
constexpr uint8_t unknown = 0xff;

// SC1 wireless status payload: 11 bytes, percent at wire offset 14.
inline bool decode(const uint8_t *report, uint16_t len, uint8_t &percent)
{
 if (!report || len != 64 || report[0] != 1 || report[1] != 0 ||
     report[2] != 4 || report[3] != 11 || report[14] > 100)
  return false;
 percent = report[14];
 return true;
}
constexpr uint8_t capacity(uint8_t raw) { return raw <= 100 ? raw : 100; }

// Preserve the existing USB-full status when telemetry is unavailable.
// Real AA battery telemetry is discharging, not USB charging.
constexpr uint8_t ds4(uint8_t raw)
{
 return raw <= 100 ? raw / 10 : 0x1b;
}
constexpr uint8_t ds3(uint8_t raw)
{
 const uint8_t pct = capacity(raw);
 return pct < 13 ? 1 : pct < 38 ? 2 : pct < 63 ? 3 : pct < 88 ? 4 : 5;
}
constexpr uint8_t switchPro(uint8_t raw)
{
 const uint8_t pct = capacity(raw);
 return pct >= 70 ? 0x80 : pct >= 50 ? 0x60 :
        pct >= 30 ? 0x40 : pct >= 10 ? 0x20 : 0;
}
}

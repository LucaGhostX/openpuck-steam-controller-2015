#pragma once
#include <stdint.h>
namespace pairing {
constexpr uint32_t magic = 0x50414952u; // PAIR
inline void arm(volatile uint32_t &a, volatile uint32_t &b) { a=magic; b=~magic; }
inline bool consume(volatile uint32_t &a, volatile uint32_t &b, bool watchdogReset) {
 const bool requested=watchdogReset && a==magic && b==~magic;
 a=0; b=0; return requested;
}
}

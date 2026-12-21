#pragma once
#include <stdint.h>
enum { clk_sys };
inline uint32_t clock_get_hz(int) { return 120000000; }

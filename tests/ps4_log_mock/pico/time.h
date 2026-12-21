#pragma once
#include <stdint.h>
extern uint64_t fake_us;
inline uint64_t time_us_64(){return fake_us;}

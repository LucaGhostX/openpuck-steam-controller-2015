#pragma once
#include <stdint.h>
#include <cassert>
extern unsigned bootResets;
inline void reset_usb_boot(uint32_t gpio, uint32_t mask) {
 assert(gpio==0 && mask==0);
 ++bootResets;
}

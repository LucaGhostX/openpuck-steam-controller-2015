#pragma once
#include <stdint.h>
// Four storage entries retain upstream report builders and callback tables unchanged.
// Only slot 0 is ever populated in the RP2040 single-controller port.
#define NSLOT 4
struct Slot { bool used; };
extern Slot g_slot[NSLOT];
extern unsigned long g_connReplyMs[NSLOT];

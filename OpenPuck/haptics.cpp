#include "haptics.h"
#include "bonds.h"
#include <Arduino.h>
bool hapticSteamRumble(uint16_t, uint16_t, uint8_t) { return false; }
bool hapticLinkUp(int slot)
{
 return (slot == -1 || slot == 0) && g_slot[0].used && millis() - g_connReplyMs[0] < 300u;
}
bool haptic82Blocked(int) { return true; }
bool relayEnqueue(uint8_t, const uint8_t *, uint8_t, bool, uint8_t, bool) { return false; }

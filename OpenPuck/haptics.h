#pragma once
#include <stdint.h>
// Return false until a Steam Controller 2015 output translator has been implemented.
bool hapticSteamRumble(uint16_t low, uint16_t high, uint8_t slot = 0);
bool hapticLinkUp(int slot = -1);
bool haptic82Blocked(int slot = -1);
bool relayEnqueue(uint8_t rid, const uint8_t *payload, uint8_t plen,
                  bool isHaptic, uint8_t slot = 0xff, bool expectReply = false);

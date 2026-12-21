#pragma once
#include <stdint.h>
#define MODE_XBOX 1
#define MODE_SW_HORI 2
#define MODE_SW_PRO 4
#define MODE_PS5_GAME 7
#define MODE_DS4_GAME 8
#define MODE_PS3 9
#define MODE_XBOX_OG 10
#define MODE_DINPUT 11
#define MODE_SINPUT 12
#define MODE_GAMECUBE 14
#define REQUEST_WEB_PAIRING 0xFE
#define PS_OFF 0
#define PS_LEFT 1
#define PS_RIGHT 2
#define USB_STREAM_MS 4u
#define PORT_TOUCH_OUTPUT 0
#ifndef PORT_DIAG_CDC
#define PORT_DIAG_CDC 0
#endif
#ifndef PORT_BOOT_MODE
#define PORT_BOOT_MODE MODE_XBOX
#endif
extern uint8_t g_usbMode;
extern uint8_t g_abSwap, g_back[4], g_qamMap, g_padHaptics, g_rumble;
extern uint8_t g_padStick[2];
extern uint8_t g_swGyroLegacy;
bool modeValid(uint8_t mode);
void configLoad();
void configApplyMode(uint8_t mode);
bool configSaveMode(uint8_t mode);
static inline bool modeIsCleanPS(uint8_t mode)
{
 return mode == MODE_DS4_GAME || mode == MODE_PS5_GAME || mode == MODE_PS3;
}
void swProSaveCfg();

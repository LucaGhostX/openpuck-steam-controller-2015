#include "config.h"
#include <EEPROM.h>
#include <Arduino.h>
uint8_t g_usbMode = MODE_XBOX;
uint8_t g_abSwap = 0, g_back[4] = {}, g_qamMap = 0, g_padHaptics = 0, g_rumble = 0;
uint8_t g_padStick[2] = {PS_OFF, PS_OFF};
// Versioned magic and complement reject incompatible or erased data.
struct StoredMode { uint32_t magic; uint8_t mode, inverse; };
static constexpr uint32_t magic = 0x31504B4Fu; // OKP1
bool modeValid(uint8_t mode)
{
 switch (mode) {
 case MODE_XBOX: case MODE_SW_HORI: case MODE_SW_PRO:
 case MODE_DS4_GAME: case MODE_PS3: case MODE_XBOX_OG: case MODE_DINPUT:
 case MODE_SINPUT: case MODE_GAMECUBE: return true;
 default: return false;
 }
}
void configLoad()
{
 EEPROM.begin(256);
 StoredMode stored{};
 EEPROM.get(0, stored);
 g_usbMode = modeValid(PORT_BOOT_MODE) ? PORT_BOOT_MODE : MODE_XBOX;
 if (stored.magic == magic && stored.inverse == uint8_t(~stored.mode) && modeValid(stored.mode))
  g_usbMode = stored.mode;
#if PORT_DIAG_CDC
 g_usbMode = MODE_DINPUT;
#elif defined(PORT_FORCE_MODE)
 if (modeValid(PORT_FORCE_MODE)) g_usbMode = PORT_FORCE_MODE;
#endif
 configApplyMode(g_usbMode);
}
void configApplyMode(uint8_t mode)
{
 g_usbMode = modeValid(mode) ? mode : MODE_XBOX;
 g_back[0] = g_back[1] = 0; g_abSwap = 0;
 // Switch Pro: left grip = Capture. PlayStation: left grip = touchpad click.
 if (g_usbMode == MODE_SW_PRO) { g_back[0] = 18; g_abSwap = 1; }
 if (g_usbMode == MODE_SW_HORI) { g_back[1] = 18; g_abSwap = 1; }
 if (g_usbMode == MODE_DS4_GAME || g_usbMode == MODE_PS5_GAME) g_back[0] = 16;
}
bool configSaveMode(uint8_t mode)
{
 if (!modeValid(mode)) return false;
 StoredMode stored{};
 stored.magic = magic; stored.mode = mode; stored.inverse = uint8_t(~mode);
 EEPROM.put(0, stored);
 return EEPROM.commit();
}

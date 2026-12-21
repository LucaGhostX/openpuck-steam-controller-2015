#include <initializer_list>
#include "config.h"
#include <EEPROM.h>
#include <cassert>
MockEEPROM EEPROM;
int main() {
 assert(!modeValid(MODE_PS5_GAME));
 assert(!configSaveMode(MODE_PS5_GAME));
 configApplyMode(MODE_PS5_GAME);
 assert(g_usbMode==MODE_XBOX);
 configLoad();
 assert(g_usbMode==MODE_XBOX);
 struct Stored { uint32_t magic; uint8_t mode, inverse; };
 Stored old{0x31504B4Fu,MODE_PS5_GAME,uint8_t(~MODE_PS5_GAME)};
 EEPROM.put(0,old);
 configLoad(); assert(g_usbMode==MODE_XBOX);
 for (auto m : {MODE_XBOX, MODE_SW_HORI, MODE_SW_PRO, MODE_DS4_GAME, MODE_PS3, MODE_XBOX_OG, MODE_DINPUT, MODE_SINPUT, MODE_GAMECUBE}) {
  assert(modeValid(m)); assert(configSaveMode(m)); configLoad(); assert(g_usbMode==m);
 }
 assert(configSaveMode(MODE_DS4_GAME)); configLoad(); assert(g_back[0]==16);
}

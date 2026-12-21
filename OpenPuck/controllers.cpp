#include "controllers.h"
#include "config.h"
#include "mode_xinput.h"
#include "mode_xbox_og.h"
#include "mode_ps3.h"
#include "mode_hidgyro.h"
#include "mode_ps5.h"
#include "mode_switch_pro.h"
#include "mode_switch_hori.h"
#include "mode_dinput.h"
#include "mode_sinput.h"
#include "mode_gamecube.h"
IController *g_active = nullptr;
IController *controllerFor(uint8_t mode)
{
 switch (mode) {
 case MODE_XBOX: return &g_xboxCtl;
 case MODE_XBOX_OG: return &g_xboxOgCtl;
 case MODE_PS3: return &g_ps3Ctl;
 case MODE_DS4_GAME: return &g_hidGyroCtl;
 // Retain the implementation, but do not expose the retired personality.
 case MODE_PS5_GAME: return nullptr;
 case MODE_SW_PRO: return &g_switchPro;
 case MODE_SW_HORI: return &g_switchHori;
 case MODE_DINPUT: return &g_dinputCtl;
 case MODE_SINPUT: return &g_sinputCtl;
 case MODE_GAMECUBE: return &g_gamecubeCtl;
 default: return nullptr;
 }
}

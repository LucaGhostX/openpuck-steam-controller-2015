#pragma once
#include <stdint.h>
#include <stddef.h>
#include "config.h"
#include "triton.h"
#include "steam_host.h"
#ifdef PORT_PS4_LOG
enum class Ps4LogBoot { Normal, Pairing, Capture, AutoCapture, PadCapture };
Ps4LogBoot ps4LogBoot(bool pairingRequested, uint8_t selectedMode=MODE_XBOX, bool resumeManual=false);
void ps4HostProbeBegin(bool enabled);
bool ps4HostProbeMatched();
uint8_t ps4LogCaptureMode();
bool ps4LogSwitchSwap();
bool ps4LogGameCubeSwap();
uint8_t ps4LogDualTouch();
bool ps4LogRightPadMouse();
uint8_t ps4LogHapticSetting(unsigned pad);
uint8_t ps4LogHapticModes();
size_t ps4LogReadCredentials(uint8_t *out,size_t capacity);
void ps4LogWebInput(const PuckInput &input, bool connected, bool receiving);
void ps4LogWebBegin();
void ps4LogWebTask();
#ifndef PORT_NO_DIAGNOSTICS
void ps4LogStart();
void ps4LogTask(bool mounted);
void ps4LogHostSample(const SteamHostStats &stats, bool connected);
void ps4LogFinish(bool manual, bool pairingSave=false);
bool ps4LogPersist();
bool ps4LogPadPersist();
void ps4LogInputQueued(bool psPressed);
void ps4LogEvent(uint8_t kind, uint8_t a=0, uint8_t b=0,
                 uint16_t x=0, uint16_t y=0, uint16_t z=0, uint16_t w=0);
#endif
#endif
#if !defined(PORT_PS4_LOG) || defined(PORT_NO_DIAGNOSTICS)
inline void ps4LogEvent(uint8_t, uint8_t=0, uint8_t=0,
                        uint16_t=0, uint16_t=0, uint16_t=0, uint16_t=0) {}
#endif

#include <Arduino.h>
#include <Adafruit_TinyUSB.h>
#include <hardware/watchdog.h>
#include "config.h"
#include "controllers.h"
#include "identity.h"
#include "input_state.h"
#include "steam_host.h"
#include "pad_haptics.h"
#include "usb_tx.h"
#include "ps4_log.h"
#include "gamepad_util.h"
#ifdef PORT_PS4_LOG
#include <hardware/structs/watchdog.h>
#include "pairing_boot.h"
#include "ps4_host_probe.h"
#include "mode_hidgyro.h"
#include "mode_gamecube.h"
#include "ps4_auth.h"
#include "ps4_log_wire.h"
#include "log_save_button.h"
#include "pad_trace.h"
#include <atomic>
// RSA runs outside USB callbacks; reserve the documented separate core 1 stack.
bool core1_separate_stack=true;
static bool webMode;
static std::atomic<bool> workerStart{false};
#ifndef PORT_NO_DIAGNOSTICS
static bool captureMode, manualCapture, padCapture;
static std::atomic<bool> workerStop{false}, workerStopped{false};
static pslog::SaveButton saveButton;
static bool saveAttempt;
static uint32_t lastHostSample;

// Stop servicing both USB roles before persistence. Core 1 acknowledges
// between worker calls, with interrupts enabled for flash coordination.
static bool logSaveTask(bool pairingSave)
{
 const bool pressed=saveButton.pressed(digitalRead(pslog::savePin)==LOW,millis());
 if ((pressed || pairingSave) && (captureMode || padCapture) && !saveAttempt) {
  if (!workerStop.load()) {
   if(padCapture) padtrace::ring().freeze();
   else ps4LogFinish(true, pairingSave);
   TinyUSBDevice.detach();
   workerStop.store(true);
  }
  saveAttempt=true;
 }
 if (!workerStop.load()) return false;
 if (saveAttempt && workerStopped.load()) {
  saveAttempt=false;
  if (padCapture ? ps4LogPadPersist() : ps4LogPersist()) {
   pairing::arm(watchdog_hw->scratch[2],watchdog_hw->scratch[3]);
   watchdog_reboot(0,0,0);
   while (true) tight_loop_contents();
  }
 }
 // Failed save: retain RAM and allow a fresh press to retry.
 return true;
}
#endif
#endif
// Core 0 owns both USB roles and all mode state.
static uint8_t usbConfig[512] __attribute__((aligned(4)));
static uint32_t lastSequence = 0;
static uint32_t lastDiag = 0;
#if PORT_DIAG_CDC
static uint32_t lastDiagReports = 0;
#endif
static bool wasMounted = false;
void setup()
{
 pinMode(LED_BUILTIN, OUTPUT);
#ifdef PORT_PS4_LOG
 pinMode(pslog::savePin, INPUT_PULLUP);
#endif
 configLoad(); genSerial();
 TinyUSBDevice.detach();
 delay(30);
#if PORT_DIAG_CDC
 // Keep Arduino-Pico's pre-existing CDC interface in the diagnostic DInput build.
 Serial.begin(115200);
#else
 TinyUSBDevice.clearConfiguration();
#endif
 TinyUSBDevice.setConfigurationBuffer(usbConfig, sizeof usbConfig);
 TinyUSBDevice.setSerialDescriptor(g_unit);
#ifdef PORT_PS4_LOG
 const bool watchdogReset=watchdog_caused_reboot();
 const bool consoleBoot=ps4host::isConsole(watchdog_hw->scratch[2],
                                         watchdog_hw->scratch[3], watchdogReset);
 const bool resumeManual=consoleBoot && watchdog_hw->scratch[2]==ps4host::consoleManual;
 const bool requested=pairing::consume(watchdog_hw->scratch[2], watchdog_hw->scratch[3], watchdogReset);
 const auto boot=ps4LogBoot(requested || digitalRead(pslog::savePin)==LOW,
                            g_usbMode, resumeManual);
 webMode = boot==Ps4LogBoot::Pairing;
#ifndef PORT_NO_DIAGNOSTICS
 manualCapture = boot==Ps4LogBoot::Capture;
 padCapture = boot==Ps4LogBoot::PadCapture;
 captureMode = manualCapture || boot==Ps4LogBoot::AutoCapture;
 if (manualCapture) configApplyMode(ps4LogCaptureMode());
 else if (resumeManual) configApplyMode(MODE_DS4_GAME);
#else
 if (resumeManual) configApplyMode(MODE_DS4_GAME);
#endif
 if (g_usbMode==MODE_SW_PRO || g_usbMode==MODE_SW_HORI) g_abSwap=ps4LogSwitchSwap();
 g_gamecubeCtl.setFaceSwap(ps4LogGameCubeSwap());
 g_psDualTouch=ps4LogDualTouch();
 steamHostSetRightPadDefault(ps4LogRightPadMouse());
 steamHostSetDualTouch(!webMode && (g_usbMode==MODE_DS4_GAME ||
                       g_usbMode==MODE_PS5_GAME) ? g_psDualTouch : uint8_t(PS_TOUCH_SINGLE));
 steamHostSetHaptics(webMode ? 0 : g_usbMode, ps4LogHapticSetting(0),
                      ps4LogHapticSetting(1), ps4LogHapticModes());
 const bool ds4=g_usbMode==MODE_DS4_GAME;
 g_hidGyroCtl.setConsoleProfile(ds4 && consoleBoot);
 ps4HostProbeBegin(ds4 && !consoleBoot && !webMode);
 if (webMode) {
  // Runtime only: keep Xbox-specific USB callbacks out of the configurator.
  g_usbMode=REQUEST_WEB_PAIRING;
  ps4LogWebBegin();
  TinyUSBDevice.attach();
  steamHostBegin();
  workerStart.store(true);
  return;
 }
#else
 steamHostSetHaptics(g_usbMode, pad_haptics::defaultSetting,
                      pad_haptics::defaultSetting);
#endif
 g_active = controllerFor(g_usbMode);
 if (!g_active) { g_usbMode = MODE_XBOX; g_active = controllerFor(g_usbMode); }
 if (g_active->dynamicMount()) {
  g_active->usbIdentity();
  g_active->beginPool(); // single HID registers itself exactly once
 } else g_active->begin();
 usbTxBegin();
#ifdef PORT_PS4_LOG
#ifndef PORT_NO_DIAGNOSTICS
 if (captureMode) ps4LogStart();
#endif
 if(ds4 && consoleBoot) {
  const bool ready=ps4AuthBegin();
  ps4LogEvent(pslog::AuthState,ready?9:10);
 }
#endif
 TinyUSBDevice.attach();
 steamHostBegin();
#ifdef PORT_PS4_LOG
 workerStart.store(true);
#endif
}
#ifdef PORT_PS4_LOG
void setup1() {
 // The worker must not run before core 0 has finished boot initialization.
 while (!workerStart.load()) tight_loop_contents();
}
void loop1() {
#ifndef PORT_NO_DIAGNOSTICS
 if (workerStop.load()) {
  workerStopped.store(true);
  while (true) tight_loop_contents();
 }
#endif
 ps4AuthWorker();
}
#endif
void loop()
{
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
 if (!webMode && logSaveTask(false)) return;
#endif
 steamHostTask();
#ifdef PORT_PS4_LOG
 if (webMode) {
  static uint32_t lastPreview=0;
  const uint32_t now=millis();
  if (now-lastPreview>=20) {
   lastPreview=now;
   const InputSnapshot s=steamHostSnapshot();
   const uint32_t sampleNow=millis();
   const bool connected=s.connected && uint32_t(sampleNow-s.report_ms)<300u;
   ps4LogWebInput(s.input, connected, s.receivingPhysicalInput(sampleNow));
  }
  ps4LogWebTask(); return;
 }
 if (ps4HostProbeMatched()) {
  // The USB identity is fixed for enumeration. Use the existing safe
  // watchdog boot path rather than rebuilding live TinyUSB interfaces.
  ps4HostProbeBegin(false);
  TinyUSBDevice.detach();
  delay(100);
#ifndef PORT_NO_DIAGNOSTICS
  const bool resumeCapture=manualCapture;
#else
  const bool resumeCapture=false;
#endif
  ps4host::arm(watchdog_hw->scratch[2], watchdog_hw->scratch[3], resumeCapture);
  watchdog_reboot(0,0,0);
  while (true) tight_loop_contents();
 }
#endif

 InputSnapshot s = steamHostSnapshot();
 const uint32_t now = millis();
 const bool connected = s.connected && uint32_t(now - s.report_ms) < 300u;
 const bool mounted = TinyUSBDevice.mounted();
 const bool update = s.sequence != lastSequence || connected != g_slot[0].used || (mounted && !wasMounted);
 if (update) {
  lastSequence = s.sequence;
  g_in[0] = connected ? s.input : PuckInput{};
  g_slot[0].used = connected;
  g_connReplyMs[0] = connected ? (s.report_ms ? s.report_ms : 1) : 0;
 }
 g_active->task();
 // Push-based Xbox and Xbox OG must also republish after USB re-enumerates.
 if (update) g_active->onInput(0, connected);
 wasMounted = mounted;
 usbTxPump();
#ifdef PORT_PS4_LOG
 ps4AuthPoll();
#ifndef PORT_NO_DIAGNOSTICS
 if (captureMode) {
  if (now-lastHostSample>=100u) {
   lastHostSample=now;
   ps4LogHostSample(steamHostStats(),connected);
  }
  ps4LogTask(mounted);
 }
#endif
#endif
 if (s.mode_request) {
  steamHostAckMode(s.mode_request);
#ifdef PORT_PS4_LOG
  if (s.mode_request==REQUEST_WEB_PAIRING && connected) {
#ifndef PORT_NO_DIAGNOSTICS
   if(captureMode || padCapture) { logSaveTask(true); return; }
#endif
   TinyUSBDevice.detach();
   delay(100);
   pairing::arm(watchdog_hw->scratch[2],watchdog_hw->scratch[3]);
   watchdog_reboot(0,0,0);
   while (true) tight_loop_contents();
  }
#ifndef PORT_NO_DIAGNOSTICS
  if (manualCapture || padCapture) return; // one-shot fixed personality
#endif
#endif
#if !PORT_DIAG_CDC && !defined(PORT_FORCE_MODE)
  if (modeValid(s.mode_request) && s.mode_request != g_usbMode) {
   TinyUSBDevice.detach();
   delay(100);
   // EEPROM commit is performed on core 0; Arduino-Pico coordinates flash access.
   if (configSaveMode(s.mode_request)) {
    watchdog_reboot(0, 0, 0);
    while (true) tight_loop_contents();
   }
   TinyUSBDevice.attach();
  }
#endif
 }
 digitalWrite(LED_BUILTIN, connected ? HIGH : ((now / 500u) & 1u));
#if PORT_DIAG_CDC
 if (Serial && now - lastDiag >= 250 && Serial.availableForWrite() >= 32) {
  const uint32_t period = now - lastDiag;
  lastDiag = now;
  const auto hs = steamHostStats();
  const uint32_t hz = (hs.reports - lastDiagReports) * 1000u / period;
  lastDiagReports = hs.reports;
  Serial.printf("host=%u itf=%u reports=%lu hz=%lu dt_us=%lu unlock=%lu fail=%lu link=%u btn=%08lX L=%d,%d R=%d,%d trig=%u,%u padL=%d,%d padR=%d,%d imu_cfg=%lu imu_packets=%lu a=%d,%d,%d g=%d,%d,%d t_us=%lu\r\n",
   hs.initialized, hs.interfaces, (unsigned long)hs.reports, (unsigned long)hz, (unsigned long)hs.reportIntervalUs, (unsigned long)hs.unlocks,
   (unsigned long)hs.failures, connected, (unsigned long)g_in[0].buttons,
   g_in[0].lx,g_in[0].ly,g_in[0].rx,g_in[0].ry,g_in[0].lt,g_in[0].rt,
   g_in[0].lpx,g_in[0].lpy,g_in[0].rpx,g_in[0].rpy,
   (unsigned long)hs.imuConfigs,(unsigned long)hs.imuReports,
   g_in[0].ax,g_in[0].ay,g_in[0].az,g_in[0].gx,g_in[0].gy,g_in[0].gz,
   (unsigned long)g_in[0].imuTimestampUs);
 }
#endif
}

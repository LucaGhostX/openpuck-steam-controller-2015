// SC1 HID protocol references: Linux hid-steam, SDL and SC raw protocol docs.
// Independent Pico host/scheduler integration; see NOTICE.md and README.md.
#include <Arduino.h>
#include <string.h>
#include <pio_usb.h>
#include <Adafruit_TinyUSB.h>
#include <hardware/clocks.h>
#include <pico/mutex.h>
#include "steam_host.h"
#include "steam2015.h"
#include "config.h"
#include "input_state.h"
#include "battery.h"
#include "pad_haptics.h"
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
#include "pad_trace.h"
#endif
#if !defined(ARDUINO_ARCH_RP2040) || !defined(USE_TINYUSB) || defined(USE_TINYUSB_HOST)
#error Select Raspberry Pi Pico, Adafruit TinyUSB (device, not native host).
#endif
#if !CFG_TUH_RPI_PIO_USB || !CFG_TUD_ENABLED || !CFG_TUH_ENABLED
#error Native device plus PIO host are required; install Pico PIO USB.
#endif
#if CFG_TUH_HID < 5
#error At least five host HID instances are required for the dongle.
#endif
#if F_CPU != 120000000L
#error Select 120 MHz CPU speed.
#endif
static Adafruit_USBH_Host usbHost;
static constexpr uint32_t timeoutMs = 300;
enum class UnlockStep : uint8_t { None, Buttons, RightPad, Imu, PairTone, PadTick };
struct Interface {
 bool active, sawInput, controllerPresent;
 uint8_t batteryPercent = battery::unknown;
 UnlockStep pending, inFlight;
 uint8_t addr, instance, number, rightAttempts, imuAttempts;
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
 uint8_t tracePad=0;
#endif
 uint32_t retryReceive, retryUnlock;
#ifdef PORT_PS4_LOG
 bool pairPending, pairSent, pairDone;
 uint32_t pairStart, pairRetry, pairReady;
#endif
};
static Interface interfaces[CFG_TUH_HID] = {};
static int selected = -1;
static uint32_t lastInput = 0, lastInputUs = 0;
static PuckInput idleInput{};
static bool idle = false;
static uint32_t idlePublish = 0;
static Steam2015Decoder decoder;
void steamHostSetRightPadDefault(bool mouse) { decoder.mouse_mode=mouse; decoder.resetMotion(); }
static pad_haptics::Engine haptics;
static uint8_t hapticMode = 0;
static uint8_t padPulse[64];
// Both USB roles and configuration run on core 0.
void steamHostSetHaptics(uint8_t mode, uint8_t left, uint8_t right, uint8_t modes)
{
 hapticMode = mode;
 haptics.setting[0] = pad_haptics::validSetting(left) ? left : pad_haptics::defaultSetting;
 haptics.setting[1] = pad_haptics::validSetting(right) ? right : pad_haptics::defaultSetting;
 haptics.modes = modes <= pad_haptics::allModes ? modes : pad_haptics::allModes;
 haptics.reset();
}
// Protocol values, not code imported from a controller firmware or driver.
// 0x81 clears digital mappings; 0x87 writes settings (id, LE16 value).
// Right pad mode 0x08 = 0x0007 disables its built-in mouse, not raw input.
// Preserve left pad mode: our decoder relies on its hardware D-pad bits.
static uint8_t clearButtons[64] = {0x81};
static uint8_t disableRightMouse[64] = {0x87, 0x03, 0x08, 0x07, 0x00};
// 0x30 = IMU mode; 0x18 enables raw acceleration and angular velocity.
static uint8_t enableImu[64] = {0x87, 0x03, 0x30, 0x18, 0x00};
#ifdef PORT_PS4_LOG
// SC1 0x8f feature pulse: left pad (legacy selector 1), 500us on/off,
// 100 pulses, 0dB. Protocol reference: Linux hid-steam.c, haptic pulse.
// Independent of game rumble and the disabled native right-pad mouse.
static uint8_t pairingTone[64] = {0x8f, 8, 1, 0xf4, 1, 0xf4, 1, 100, 0, 0};
static void cancelPair(Interface &s) { s.pairPending = s.pairSent = s.pairDone = false; }
#endif
static SteamHostStats live{}, publishedStats{};
static void requestUnlock(Interface &s, uint32_t now)
{
 ++live.unlockRequests;
 s.pending = UnlockStep::Buttons;
 s.rightAttempts = 0;
 s.imuAttempts = 0;
 s.retryUnlock = now;
}
auto_init_mutex(statsMutex);
static uint8_t dualTouchEnabled = PS_TOUCH_SINGLE;
void steamHostSetDualTouch(uint8_t enabled) {
 mutex_enter_blocking(&statsMutex);
 dualTouchEnabled=enabled;
 mutex_exit(&statsMutex);
}
static uint8_t dualTouchActive() {
 mutex_enter_blocking(&statsMutex);
 const uint8_t enabled=dualTouchEnabled;
 mutex_exit(&statsMutex);
 return enabled;
}
static void publishStats()
{
 mutex_enter_blocking(&statsMutex);
 publishedStats = live;
 mutex_exit(&statsMutex);
}
SteamHostStats steamHostStats()
{
 mutex_enter_blocking(&statsMutex);
 SteamHostStats s = publishedStats;
 mutex_exit(&statsMutex);
 return s;
}
static int find(uint8_t addr, uint8_t instance)
{
 for (unsigned i = 0; i < CFG_TUH_HID; ++i)
  if (interfaces[i].active && interfaces[i].addr == addr && interfaces[i].instance == instance) return int(i);
 return -1;
}
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
static void traceBoundary(uint16_t flags, uint32_t elapsedUs=0)
{
 auto &trace=padtrace::ring();
 if(trace.active) trace.push({elapsedUs,0,flags,0,0,0,0,0,0,micros()});
}
static int16_t traceVelocity(float v, uint16_t &flags)
{
 if(v>32767) { flags|=padtrace::FilterClipped; return 32767; }
 if(v<-32768) { flags|=padtrace::FilterClipped; return -32768; }
 return static_cast<int16_t>(v);
}
static void traceInput(const uint8_t *report, const PuckInput &in,
                       uint32_t elapsedUs, bool newSource, uint8_t layout, uint32_t nowUs)
{
 using namespace padtrace;
 auto &trace=ring();
 if(!trace.active) return;
 uint16_t flags=0;
 if(report[10]&0x10) flags|=Touch;
 if(report[10]&0x04) flags|=RightClick;
 if(decoder.mouse_mode) flags|=Mouse;
 if(decoder.report_counter_active) flags|=Counter;
 if(decoder.repeated_us) flags|=Duplicate;
 if(decoder.prev_touch) flags|=Gesture;
 if(decoder.coast_start_speed>0) flags|=Coast;
 if(decoder.stationary_ms>0) flags|=Stationary;
 if(newSource) flags|=NewSource;
 if(psTouchRightModifier(layout,in.buttons)) flags|=TouchOverride;
 if(decoder.pairing_held) flags|=PairingHold;
 const int16_t vx=traceVelocity(decoder.filt_dx,flags);
 const int16_t vy=traceVelocity(decoder.filt_dy,flags);
 const uint16_t sequence=uint16_t(report[4]) | (uint16_t(report[5])<<8);
 const uint8_t pending=uint8_t(haptics.pads[0].pending | (haptics.pads[1].pending<<1));
 trace.push({elapsedUs,sequence,flags,in.rpx,in.rpy,in.rx,in.ry,vx,vy,
  nowUs,decoder.traceSampleUs,decoder.traceRawVx,decoder.traceRawVy,
  decoder.filt_dx,decoder.filt_dy,uint8_t(haptics.pads[0].role),
  uint8_t(haptics.pads[1].role),pending,
  uint8_t(haptics.setting[0] | (haptics.setting[1]<<4))});
 // Preserve the useful interval before the one-second save chord and
 // pairing tone; the original shortcut still has to complete normally.
 if(decoder.pairing_held) trace.pauseForPairing();
}
#endif
static void releaseInput(uint32_t now, bool preserve = false)
{
#ifdef PORT_PS4_LOG
 if (selected >= 0) cancelPair(interfaces[selected]);
#endif
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
 padtrace::ring().resumePairing();
 traceBoundary(padtrace::Disconnected,uint32_t(micros()-lastInputUs));
#endif
 if (!preserve) { selected = -1; idleInput = {}; }
 idle = preserve;
 idlePublish = now;
 haptics.reset();
 decoder.resetPairingHold();
 decoder.resetMotion();
 decoder.resetLeftAxes();
 decoder.chord_latched = false;
 steamHostPublish(idleInput, preserve, 0, now, false);
}
static void arm(Interface &s, uint32_t now)
{
 s.retryReceive = now + 10;
 if (!tuh_hid_receive_report(s.addr, s.instance)) ++live.failures;
}
extern "C" void tuh_hid_mount_cb(uint8_t addr, uint8_t instance, const uint8_t *, uint16_t)
{
 uint16_t vid = 0, pid = 0;
 if (!tuh_vid_pid_get(addr, &vid, &pid) || vid != 0x28de || (pid != 0x1142 && pid != 0x1102)) return;
 tuh_itf_info_t info{};
 if (!tuh_hid_itf_get_info(addr, instance, &info)) return;
 const uint8_t number = info.desc.bInterfaceNumber;
 if (!((pid == 0x1142 && number >= 1 && number <= 4) || (pid == 0x1102 && number == 2))) return;
 int i = find(addr, instance);
 if (i < 0) for (unsigned n = 0; n < CFG_TUH_HID; ++n) if (!interfaces[n].active) { i = int(n); break; }
 if (i < 0) { ++live.failures; return; }
 auto &s = interfaces[i];
 if (!s.active) { ++live.interfaces; ++live.mounts; }
 s = {}; s.active = true; s.addr = addr; s.instance = instance; s.number = number;
 s.controllerPresent = pid == 0x1102;
 requestUnlock(s, millis());
 arm(s, millis());
 publishStats();
}
static void unmount(int i)
{
 if (i < 0 || !interfaces[i].active) return;
 if (selected == i) releaseInput(millis());
 interfaces[i] = {};
 --live.interfaces; ++live.unmounts;
 publishStats();
}
extern "C" void tuh_hid_umount_cb(uint8_t addr, uint8_t instance) { unmount(find(addr, instance)); }
extern "C" void tuh_umount_cb(uint8_t addr)
{
 for (unsigned i = 0; i < CFG_TUH_HID; ++i) if (interfaces[i].active && interfaces[i].addr == addr) unmount(int(i));
}
extern "C" void tuh_hid_set_report_complete_cb(uint8_t addr, uint8_t instance, uint8_t id, uint8_t type, uint16_t len)
{
 int i = find(addr, instance);
 if (i < 0 || id != 0 || type != HID_REPORT_TYPE_FEATURE) return;
 auto &s = interfaces[i];
 const auto completed = s.inFlight;
 if (completed == UnlockStep::None) return;
 s.inFlight = UnlockStep::None;
 const uint32_t now = millis();
 if (completed == UnlockStep::PadTick) {
  if (len != sizeof padPulse) ++live.failures;
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
  auto &trace=padtrace::ring();
  if(trace.active) trace.pushEvent({micros(),padtrace::HapticComplete,
     s.tracePad,uint8_t(len==sizeof padPulse),0,len,0,0,0});
#endif
  return;
 }
#ifdef PORT_PS4_LOG
 if (completed == UnlockStep::PairTone) {
  if (s.pairPending && s.pairSent) {
   if (len == sizeof pairingTone) { s.pairDone = true; s.pairReady = now + 150; }
   else { ++live.failures; s.pairSent = false; s.pairRetry = now + 20; }
  }
  return; // never disturb the Lizard/IMU state machine
 }
#endif
 if (len != sizeof clearButtons) {
  ++live.failures;
  if (s.pending == UnlockStep::None) {
   if (completed == UnlockStep::Buttons ||
       (s.controllerPresent && completed == UnlockStep::RightPad && s.rightAttempts < 3) ||
       (s.controllerPresent && completed == UnlockStep::Imu && s.imuAttempts < 3)) {
    s.pending = completed;
    s.retryUnlock = now + 100;
   } else if (s.controllerPresent && completed == UnlockStep::RightPad) {
    // Motion setup must not depend on the success of the optional mouse setting.
    s.pending = UnlockStep::Imu;
    s.retryUnlock = now + 20;
   }
  }
  return;
 }
 // A connection or first-input event during the transfer starts a fresh sequence.
 if (s.pending != UnlockStep::None) return;
 if (completed == UnlockStep::Buttons && s.controllerPresent) {
  s.pending = UnlockStep::RightPad;
  s.retryUnlock = now + 20;
 } else if (completed == UnlockStep::RightPad && s.controllerPresent) {
  ++live.unlocks;
  s.pending = UnlockStep::Imu;
  s.retryUnlock = now + 20;
 } else if (completed == UnlockStep::Imu && s.controllerPresent) {
  ++live.imuConfigs;
 }
}
extern "C" void tuh_hid_report_received_cb(uint8_t addr, uint8_t instance, const uint8_t *report, uint16_t len)
{
 int i = find(addr, instance);
 if (i < 0) return;
 auto &s = interfaces[i];
 ++live.rawReports;
 uint32_t now = millis();
 uint8_t copy[64];
 const bool valid = report && len <= sizeof copy;
 if (valid) memcpy(copy, report, len);
 arm(s, now); // re-arm after copying the transfer buffer
 if (!valid) return;
 report = copy;
 // Status events are not input or link events, even if their sequence
 // bytes happen to match a link-event pattern.
 if (len >= 3 && report[0] == 1 && report[1] == 0 && report[2] == 4) {
  if (battery::decode(report, len, s.batteryPercent) && selected == i)
   idleInput.batteryPercent = s.batteryPercent;
  return;
 }
 bool connect = (len >= 5 && report[2] == 3 && report[4] == 2) ||
                (len >= 6 && report[3] == 3 && report[5] == 2);
 bool disconnect = (len >= 5 && report[2] == 3 && report[4] == 1) ||
                   (len >= 6 && report[3] == 3 && report[5] == 1);
 if (connect || disconnect) {
  s.batteryPercent = battery::unknown;
  if (selected == i) {
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
   padtrace::ring().resumePairing();
   traceBoundary(padtrace::LinkReset);
#endif
   releaseInput(now);
  }
#ifdef PORT_PS4_LOG
  cancelPair(s);
#endif
 }
 if (disconnect) {
  ++live.disconnects;
  s.controllerPresent = false;
  s.sawInput = false;
  s.pending = UnlockStep::None;
 }
 if (connect) {
  ++live.connects;
  s.controllerPresent = true;
  s.sawInput = false;
  requestUnlock(s, now);
 }
 if (len < 24 || len > 64 || report[0] != 1 || report[2] != 1) return;
 if (!s.sawInput) {
  s.sawInput = true;
  s.controllerPresent = true;
  requestUnlock(s, now);
 }
 if (selected >= 0 && selected != i && now - lastInput < timeoutMs) return;
 const bool newSource = selected != i || idle;
 if (newSource) {
  if (selected != i) idleInput = {};
#ifdef PORT_PS4_LOG
  if (selected >= 0) cancelPair(interfaces[selected]);
  cancelPair(s);
#endif
  haptics.reset();
  decoder.resetMotion(); decoder.resetLeftAxes(); decoder.resetPairingHold(); decoder.chord_latched = false; selected = i;
 }
 const uint32_t nowUs = micros();
 const uint32_t elapsedUs = newSource ? 8000u : uint32_t(nowUs - lastInputUs);
 PuckInput in{}; uint8_t request = 0;
 const uint8_t layout = dualTouchActive();
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
 auto &trace=padtrace::ring();
 if(newSource || (elapsedUs>100000u && !s.pairPending)) trace.resumePairing();
 // Collect decoder diagnostics on the release report too, if it resumes.
 decoder.traceEnabled=trace.active || trace.provisional;
#endif
 if (!decoder.decode(report, len, in, request, elapsedUs, layout)) return;
 in.batteryPercent = idleInput.batteryPercent = s.batteryPercent;
 // Observe existing motion state; never feed haptics back into input mapping.
 const uint32_t inertia = decoder.hapticSpeed();
 auto roles = pad_haptics::roles(hapticMode, layout, decoder.mouse_mode, in.buttons, decoder.acc_x != 0 || decoder.acc_y != 0);
 if (!decoder.left_pad_sample) roles.left = pad_haptics::Role::Idle;
 if (request || decoder.chord_latched || decoder.pairing_held ||
     ((report[9] & 0x50) == 0x50)) haptics.reset();
 else {
#ifndef OPENPUCK_M04C_FALLBACK
  const bool external = roles.right == pad_haptics::Role::Relative ||
                        roles.right == pad_haptics::Role::Inertia;
  haptics.sample(in, roles, inertia, now, elapsedUs, external);
  auto &pad = haptics.pads[1];
  if (external && pad.role != pad_haptics::Role::Idle && decoder.motionPulse && !pad.pending) {
   pad.pending = true;
   pad.since = now;
  }
#else
  haptics.sample(in, roles, inertia, now, elapsedUs);
#endif
 }
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
 if ((!decoder.pairing_held && !s.pairPending) ||
     (request && request != REQUEST_WEB_PAIRING)) trace.resumePairing();
 traceInput(report,in,elapsedUs,newSource,layout,nowUs);
#endif
#ifdef PORT_PS4_LOG
 if (request == REQUEST_WEB_PAIRING) {
  if (!s.pairPending) {
   cancelPair(s);
   s.pairPending = true; s.pairStart = s.pairRetry = now;
  }
  request = 0;
 } else if (request) cancelPair(s); // another explicit mode request wins
 if (s.pairPending && ((s.pairDone && int32_t(now - s.pairReady) >= 0) || now - s.pairStart >= 500u)) {
  // Wait for delivery and playback before publishing the reboot request.
  // A failed/stalled audio command must never make pairing inaccessible.
  request = REQUEST_WEB_PAIRING;
#if !defined(PORT_NO_DIAGNOSTICS)
  padtrace::ring().freeze();
#endif
  cancelPair(s);
 }
#endif
 if (request) haptics.reset();
 if (len >= 40) {
  in.imuTimestampUs = nowUs;
  ++live.imuReports;
  idleInput.ax = in.ax; idleInput.ay = in.ay; idleInput.az = in.az;
  idleInput.imuTimestampUs = in.imuTimestampUs;
 }
 idle = false;
 lastInput = now; lastInputUs = nowUs;
 if (!newSource) {
  live.reportIntervalUs = elapsedUs;
  const uint32_t gap=elapsedUs/1000;
  if (gap>live.maxReportGapMs) live.maxReportGapMs=gap;
 }
 ++live.reports;
 steamHostPublish(in, true, request, now, true);
}
void steamHostBegin()
{
 static pio_usb_configuration_t cfg = PIO_USB_DEFAULT_CONFIG;
 cfg.pin_dp = 2;
 // D- is GPIO 3. No new VBUS enable GPIO or external hardware.
 live.initialized = clock_get_hz(clk_sys) == 120000000UL && usbHost.configure_pio_usb(1, &cfg) && usbHost.begin(1);
 live.lastTaskMs=millis();
 publishStats();
}
void steamHostTask()
{
 if (!live.initialized) return;
 const uint32_t entry=millis();
 const uint32_t gap=entry-live.lastTaskMs;
 if (gap>live.maxTaskGapMs) live.maxTaskGapMs=gap;
 live.lastTaskMs=entry;
 usbHost.task(0);
 const uint32_t now = millis();
 if (selected >= 0 && !idle && now - lastInput >= timeoutMs) {
  ++live.timeouts;
  releaseInput(now, interfaces[selected].controllerPresent);
 }
 // Keep the downstream watchdog alive without replaying stale buttons or gyro.
 if (idle && now - idlePublish >= 100u) {
  idlePublish = now;
  steamHostPublish(idleInput, true, 0, now, false);
 }
 // At most one asynchronous control transfer at a time; the buffer is static.
 bool busy = false;
 for (auto &s : interfaces) if (s.active && s.inFlight != UnlockStep::None) busy = true;
 for (auto &s : interfaces) {
  if (!s.active) continue;
  if (int32_t(now - s.retryReceive) >= 0 && tuh_hid_receive_ready(s.addr, s.instance)) arm(s, now);
#ifdef PORT_PS4_LOG
  if (!busy && s.pairPending && !s.pairSent && now - s.pairStart < 500u && int32_t(now - s.pairRetry) >= 0) {
   s.pairRetry = now + 20;
   if (tuh_hid_set_report(s.addr, s.instance, 0, HID_REPORT_TYPE_FEATURE, pairingTone, sizeof pairingTone)) {
    s.inFlight = UnlockStep::PairTone;
    s.pairSent = true;
    busy = true;
   } else ++live.failures;
  }
#endif
  if (!busy && s.pending != UnlockStep::None && int32_t(now - s.retryUnlock) >= 0) {
   s.retryUnlock = now + 100;
   uint8_t *command = s.pending == UnlockStep::Buttons ? clearButtons :
      s.pending == UnlockStep::RightPad ? disableRightMouse : enableImu;
   if (s.pending == UnlockStep::RightPad) ++s.rightAttempts;
   if (s.pending == UnlockStep::Imu) ++s.imuAttempts;
   if (tuh_hid_set_report(s.addr, s.instance, 0, HID_REPORT_TYPE_FEATURE, command, sizeof clearButtons)) {
    s.inFlight = s.pending;
    s.pending = UnlockStep::None;
    busy = true;
   } else {
    ++live.failures;
    if (s.pending == UnlockStep::RightPad && s.rightAttempts >= 3) {
     s.pending = s.controllerPresent ? UnlockStep::Imu : UnlockStep::None;
     s.retryUnlock = now + 20;
    } else if (s.pending == UnlockStep::Imu && s.imuAttempts >= 3) {
     s.pending = UnlockStep::None;
    }
   }
  }
 }
 // Motion pulses are always lower priority than pairing and initialization.
 if (!busy && selected >= 0) {
  auto &s = interfaces[selected];
  bool initializing = false;
  for (const auto &it : interfaces)
   if (it.active && it.pending != UnlockStep::None) initializing = true;
#ifdef PORT_PS4_LOG
  if (s.pairPending) initializing = true;
#endif
  if (!initializing && s.controllerPresent && now - lastInput < timeoutMs) {
   const int pad = haptics.ready(now);
   if (pad >= 0) {
    haptics.packet(unsigned(pad), padPulse);
    // Drop rather than retry an old tactile event; bound failed submissions too.
    haptics.consumed(unsigned(pad), now);
    const bool submitted=tuh_hid_set_report(s.addr, s.instance, 0,
                           HID_REPORT_TYPE_FEATURE,padPulse,sizeof padPulse);
    if (submitted) s.inFlight = UnlockStep::PadTick;
    else ++live.failures;
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
    s.tracePad=padPulse[2];
    auto &trace=padtrace::ring();
    if(trace.active) trace.pushEvent({micros(),padtrace::HapticSubmit,
     padPulse[2],uint8_t(submitted),padPulse[9],
     uint16_t(padPulse[3] | (padPulse[4]<<8)),
     uint16_t(padPulse[5] | (padPulse[6]<<8)),
     uint16_t(padPulse[7] | (padPulse[8]<<8)),0});
#endif
   }
  }
 }
 static uint32_t lastStats = 0;
 if (now - lastStats >= 250) { lastStats = now; publishStats(); }
}

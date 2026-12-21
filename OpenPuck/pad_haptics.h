// Phase 10 research acknowledgements: SC Controller, Ynsta steamcontroller,
// OpenSteamController/Jingle, SteamControllerSinger (Pilatomic/Roboron3042),
// SteamHapticsSinger, Steam Controller Tools, SteamControllerTool,
// Steam Controller Open Firmware, DS4MapperTest, PadForge, Linux and SDL.
// Public protocol and behaviour only; original pulse scheduler/tuning.
// Full links and provenance: README.md, PHASE10_HAPTICS.md and NOTICE.md.
#pragma once
#include "config.h"
#include "triton.h"
#include <stdint.h>
#include <math.h>
#include <string.h>

namespace pad_haptics {
constexpr uint8_t defaultSetting = 5; // enabled, low
constexpr bool validSetting(uint8_t v)
{
 return (v & 3u) != 0 && v <= 7;
}
// Retain the single-pad rate ceiling while allowing both pads to take turns.
constexpr uint32_t minSendMs = 8, minPadMs = 12, maxAgeMs = 24;

enum class Role : uint8_t { Idle, Direct, Relative, Touch, Inertia };
constexpr uint8_t mouseMode = 1, joystickMode = 2, touchMode = 4;
constexpr uint8_t allModes = mouseMode | joystickMode | touchMode;
inline Role enabledRole(Role role, uint8_t mask)
{
 const uint8_t bit = role == Role::Relative || role == Role::Inertia ? mouseMode :
  role == Role::Direct ? joystickMode : role == Role::Touch ? touchMode : 0;
 return (mask & bit) ? role : Role::Idle;
}
struct Roles { Role left, right; };
inline Roles roles(uint8_t mode, uint8_t layout, bool relative,
                   uint32_t b, bool spinning)
{
 switch (mode) {
 case MODE_XBOX: case MODE_SW_PRO: case MODE_GAMECUBE:
 case MODE_PS3: case MODE_DS4_GAME: case MODE_PS5_GAME: break;
 default: return {Role::Idle, Role::Idle};
 }
 const bool ps = mode == MODE_DS4_GAME || mode == MODE_PS5_GAME;
 const bool rt = ps && psTouchRightModifier(layout, b);
 const bool lt = ps && (layout == PS_TOUCH_SINGLE ? bool(b & TB_R4) :
  psTouchSeparateGrips(layout) ? bool(b & (layout == PS_TOUCH_CROSSED ? TB_R4 : TB_L4)) : rt);
 return {lt && (b & TB_LPADT) ? Role::Touch : Role::Idle,
  (b & TB_RPADT) ? (rt ? Role::Touch : relative ? Role::Relative : Role::Direct) :
  (!rt && relative && spinning ? Role::Inertia : Role::Idle)};
}
struct Profile {
 uint16_t step, noise;
 int8_t gainOffset;
};
constexpr Profile profile(Role role)
{
 // A direct stick or touch surface should feel less ratcheted than a ball.
 return role == Role::Direct ? Profile{1400, 120, -2} :
  role == Role::Touch ? Profile{1250, 120, -3} : Profile{850, 100, 0};
}
inline uint32_t distance(int32_t x, int32_t y)
{
 const float fx = float(x), fy = float(y);
 return uint32_t(sqrtf(fx * fx + fy * fy) + 0.5f);
}
struct Pad {
 Role role = Role::Idle;
 int16_t x = 0, y = 0;
 uint32_t travel = 0, since = 0;
 uint32_t lastSpeed = 0, inertiaRemainder = 0;
 bool pending = false;
 void sample(Role next, int16_t nx, int16_t ny, uint32_t speed,
             uint32_t now, uint32_t elapsedUs, bool external = false)
 {
  if (speed > 32768u) speed = 32768u;
  if (elapsedUs > 100000u || (next != role &&
      !(role == Role::Relative && next == Role::Inertia))) {
   *this = {}; role = next; x = nx; y = ny; lastSpeed = speed;
   return;
  }
  if (next == Role::Idle) return;
  if (next != role) {
   // Keep the distance phase across release, but discard a queued contact tick.
   role = next; pending = false; inertiaRemainder = 0;
  }
  if (pending && now - since >= maxAgeMs) pending = false;
  if (external) return;
  const Profile tuning = profile(next);
  uint32_t d;
  if (next == Role::Inertia) {
   // Integrate virtual ball velocity at 1/16 raw units per 8 ms.
   // Keep fractional travel instead of rounding it away at each report.
   const uint32_t dt = elapsedUs > 32000u ? 32000u : elapsedUs;
   const uint32_t area = (lastSpeed + speed) * dt + inertiaRemainder;
   d = area / 256000u;
   inertiaRemainder = area % 256000u;
  } else {
   d = distance(int32_t(nx)-x, int32_t(ny)-y);
   // Preserve the anchor through small jitter rather than summing every report.
   lastSpeed = speed;
   if (d < tuning.noise) return;
   x = nx; y = ny;
  }
  lastSpeed = speed;
  travel += d;
  if (travel >= tuning.step) {
   // Drop excess ticks instead of replaying a burst when the bus becomes free.
   travel %= tuning.step;
   pending = true;
   since = now;
  }
 }
};
struct Engine {
 Pad pads[2]{};
 uint8_t setting[2] = {defaultSetting, defaultSetting};
 uint8_t modes = allModes;
 uint8_t next = 0;
 uint32_t lastSend = 0, lastPad[2]{};
 bool sent = false, padSent[2]{};
 void reset() { pads[0] = {}; pads[1] = {}; }
 void sample(const PuckInput &in, Roles r, uint32_t speed,
             uint32_t now, uint32_t elapsedUs, bool external = false)
 {
  pads[0].sample(setting[0]&4 ? enabledRole(r.left, modes) : Role::Idle,
                 in.lpx, in.lpy, 0, now, elapsedUs);
  pads[1].sample(setting[1]&4 ? enabledRole(r.right, modes) : Role::Idle,
                 in.rpx, in.rpy, speed, now, elapsedUs, external);
 }
 int ready(uint32_t now)
 {
  if (sent && now - lastSend < minSendMs) return -1;
  for (unsigned i=0; i<2; ++i) {
   const unsigned p = (next+i)&1;
   if (pads[p].pending && now - pads[p].since >= maxAgeMs)
    pads[p].pending = false;
   if (pads[p].pending && (!padSent[p] || now - lastPad[p] >= minPadMs))
    return int(p);
  }
  return -1;
 }
 void consumed(unsigned p, uint32_t now)
 {
  pads[p].pending = false; next = (p+1)&1;
  sent = padSent[p] = true; lastSend = lastPad[p] = now;
 }
 void packet(unsigned p, uint8_t (&out)[64]) const
 {
  // Bounded single pulse; signed dB attenuation is the eighth payload byte.
  const uint8_t level = setting[p]&3;
  const uint16_t on = level == 1 ? 200 : level == 2 ? 325 : 500;
  const int8_t gain = (level == 1 ? -6 : level == 2 ? -3 : 0) +
   profile(pads[p].role).gainOffset;
  memset(out, 0, sizeof out);
  out[0]=0x8f; out[1]=8; out[2]=p==0 ? 1 : 0;
  out[3]=uint8_t(on); out[4]=uint8_t(on>>8);
  out[5]=0xa0; out[6]=0x0f; // 4000 us off
  out[7]=1;
  out[9]=uint8_t(gain);
 }
};
}

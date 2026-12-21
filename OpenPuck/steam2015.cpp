// Independently developed SC1 mapping and trackball behaviour,
// reimplemented against PuckInput; see NOTICE.md.
// Protocol references: SDL, Linux hid-steam, SC Controller, Ynsta steamcontroller.
// Movement research: SC Controller, DS4MapperTest, PadForge and
// lilphil/steam-controller-open-firmware. No implementation copied;
// see README.md, NOTICE.md and PHASE11_MOUSE_JOYSTICK.md.
#include "steam2015.h"
#include "config.h"
#include "trackpad_config.h"
#include "imu_wire.h"
#include <math.h>
static int16_t read16(const uint8_t *r)
{
 return static_cast<int16_t>(uint16_t(r[0]) | (uint16_t(r[1]) << 8));
}
static int16_t scaleLeftStick(int16_t value)
{
 const float scaled = value / TrackpadConfig::left_stick_full_travel;
 return static_cast<int16_t>(lroundf(fminf(32767.0f, fmaxf(-32768.0f, scaled))));
}
void Steam2015Decoder::resetLeftAxes()
{
 left_stick_x = left_stick_y = 0;
 left_pad_x = left_pad_y = 0;
 left_pad_sample = false;
}
void Steam2015Decoder::resetMotion()
{
 report_seen = report_counter_active = false;
 repeated_us = 0;
 resetGesture();
}
void Steam2015Decoder::resetGesture()
{
 kalman.reset();
 hapticTravel = 0;
 motionPulse = false;
 prev_touch = false;
 prev_x = prev_y = 0;
 stationary_ms = 0;
 acc_x = acc_y = filt_dx = filt_dy = 0;
 stage_x = stage_y = state_x = state_y = 0;
 pos_x = pos_y = 0;
 contact_age = 0;
 history_head = history_count = 0;
 coast_start_speed = 0;
 coast_elapsed_us = 0;
 stick_x = stick_y = 0;
}
bool Steam2015Decoder::repeatedPad(uint16_t seq, bool touch, int16_t x, int16_t y)
{
 // SC Controller and Ynsta identify a 16-bit sequence at bytes 4..5.
 // Require evidence of an advancing counter and matching pad state;
 // a constant/unsupported counter must never suppress real movement.
 const bool same = report_seen && seq == report_seq;
 const bool samePad = touch == report_touch &&
                      (!touch || (x == report_x && y == report_y));
 const bool repeated = same && samePad && report_counter_active;
 if (report_seen && !same) report_counter_active = true;
 else if (same && !samePad) report_counter_active = false;
 report_seen = true;
 report_seq = seq;
 report_touch = touch;
 report_x = x; report_y = y;
 return repeated;
}
void Steam2015Decoder::recordVelocity(float x, float y)
{
 using namespace TrackpadConfig;
 history[history_head] = {x, y};
 history_head = (history_head + 1) % launch_history_capacity;
 if (history_count < launch_history_capacity) ++history_count;
}
Steam2015Decoder::MotionSample Steam2015Decoder::historical() const
{
 using namespace TrackpadConfig;
 MotionSample mean{};
 if (!history_count) return mean;
 // The newest entry is excluded unless it is the only one.
 const unsigned count = history_count > 1 ? history_count - 1 : 1;
 const unsigned first = (history_head + launch_history_capacity -
                         history_count) % launch_history_capacity;
 for (unsigned i = 0; i < count; ++i) {
  const auto &h = history[(first + i) % launch_history_capacity];
  mean.x += h.x;
  mean.y += h.y;
 }
 mean.x /= count;
 mean.y /= count;
 return mean;
}
void Steam2015Decoder::beginCoast()
{
 using namespace TrackpadConfig;
 const auto mean = historical();
 history_head = history_count = 0;
 filt_dx = mean.x * coast_launch_gain;
 filt_dy = mean.y * coast_launch_gain;
 coast_start_speed = sqrtf(filt_dx*filt_dx + filt_dy*filt_dy);
 coast_elapsed_us = 0;
 if (coast_start_speed <= launch_min) {
  filt_dx = filt_dy = coast_start_speed = 0;
 }
}
static int16_t mapAxis(float z, float mag, bool fine, int16_t old,
                       uint32_t us)
{
 using namespace TrackpadConfig;
 float boost = anti_deadzone / 32767.0f;
 if (fine) boost *= powf(fabsf(z)/precision_ramp_end, 0.75f);
 const float normalized = z/output_scale + (z/mag)*boost;
 const int16_t target = static_cast<int16_t>(
   32767.0f*fminf(1.0f, fmaxf(-1.0f, normalized)));
 const float delta = fabsf(float(target)-old)/32767.0f;
 const float keep = fabsf(target) > fabsf(old) ? 0.0f :
   (1.0f-0.05f*fminf(us/10000.0f, 1.0f)) *
   (1.0f-fminf(delta, 1.0f));
 return static_cast<int16_t>(keep*old + (1.0f-keep)*target);
}
void Steam2015Decoder::mapMotion(uint32_t us)
{
 using namespace TrackpadConfig;
 const float peak = fmaxf(fabsf(filt_dx), fabsf(filt_dy));
 const float mag = sqrtf(filt_dx*filt_dx + filt_dy*filt_dy);
 if (peak < motion_threshold) {
  stick_x = stick_y = 0;
 } else {
  const bool fine = peak < precision_ramp_end;
  stick_x = mapAxis(filt_dx, mag, fine, stick_x, us);
  stick_y = mapAxis(filt_dy, mag, fine, stick_y, us);
 }
}
void Steam2015Decoder::accumulateHaptic()
{
 const float d = sqrtf(filt_dx*filt_dx + filt_dy*filt_dy);
 if (d > 100.0f) hapticTravel += d;
 if (hapticTravel >= 3000.0f) {
  hapticTravel = fmodf(hapticTravel, 3000.0f);
  motionPulse = true;
 }
}
void Steam2015Decoder::advanceCoast(uint32_t us)
{
 using namespace TrackpadConfig;
 if (!coast_start_speed) {
  stick_x = stick_y = 0;
  return;
 }
 coast_elapsed_us += us;
 while (coast_elapsed_us >= coast_step_us) {
  coast_elapsed_us -= coast_step_us;
  const float mag = sqrtf(filt_dx*filt_dx + filt_dy*filt_dy);
  const float keep = 0.90f + 0.06f*fminf(mag/200.0f, 1.0f);
  filt_dx *= keep;
  filt_dy *= keep;
  if (fmaxf(fabsf(filt_dx), fabsf(filt_dy)) < motion_threshold) {
   filt_dx = filt_dy = coast_start_speed = 0;
   coast_elapsed_us = 0;
  }
  accumulateHaptic();
  mapMotion(coast_step_us);
  if (!coast_start_speed) break;
 }
}
uint32_t Steam2015Decoder::hapticSpeed() const
{
 // Convert nominal 9 ms report displacement to the Phase 10 units.
 return uint32_t(16.0f * fminf(TrackpadConfig::launch_max, (8.0f/9.0f) *
   sqrtf(filt_dx*filt_dx + filt_dy*filt_dy)) + 0.5f);
}
bool Steam2015Decoder::decode(const uint8_t *r, uint16_t len, PuckInput &out, uint8_t &request, uint32_t elapsed_us, uint8_t dualTouch)
{
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
 if(traceEnabled) { traceSampleUs=0; traceRawVx=traceRawVy=0; }
#endif
 motionPulse = false;
 request = 0;
 if (!r || len < 24 || len > 64 || r[0] != 1 || r[2] != 1) return false;
 out = {};
 // USB state report: raw accel at 28..33, gyro at 34..39 (signed LE16).
 // SC1's gyro Y sign differs from its accelerometer convention in SDL's
 // published mapping. Normalize to the existing OpenPuck/Sony frame.
 // Physical axis direction remains a hardware acceptance test.
 if (len >= 40) {
  out.ax = read16(r + 28); out.ay = read16(r + 30); out.az = read16(r + 32);
  out.gx = read16(r + 34); out.gy = imuNegate(read16(r + 36)); out.gz = read16(r + 38);
 }
 const uint8_t a = r[8], c = r[10];
 uint8_t b = r[9];
 const bool pad_packet = c & 0x08, rt = c & 0x10, lc = c & 0x40;
 const bool shared = c & 0x80;
 const bool pad_active = pad_packet || shared;
 // Bytes 16..19 carry one coordinate pair per report. Keep independent
 // samples while both controls are active; never publish pad coordinates as stick.
 const int16_t x16 = read16(r + 16), y16 = read16(r + 18);
 if (pad_packet) {
  left_pad_x = x16; left_pad_y = y16;
  left_pad_sample = true;
  if (!shared) left_stick_x = left_stick_y = 0;
 } else {
  left_stick_x = x16; left_stick_y = y16;
  if (!shared) {
   left_pad_x = left_pad_y = 0;
   left_pad_sample = false;
  }
 }
 out.lx = scaleLeftStick(left_stick_x); out.ly = scaleLeftStick(left_stick_y);
 out.lpx = left_pad_x; out.lpy = left_pad_y;
 out.rpx = read16(r + 20); out.rpy = read16(r + 22);
 if (pad_active && left_pad_sample && !lc) {
  // Keep the hardware cardinal direction, but only allow diagonals in
  // the angular overlap region. Also filter hardware-reported diagonals
  // near a cardinal axis when usable pad coordinates are available.
  const int32_t x = out.lpx, y = out.lpy;
  const int32_t ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
  const int32_t major = ax > ay ? ax : ay;
  const int32_t minor = ax < ay ? ax : ay;
  const bool diagonal = minor > TrackpadConfig::left_diagonal_min &&
    minor >= major * TrackpadConfig::left_diagonal_ratio;
  const bool vertical = b & 0x09, horizontal = b & 0x06;
  if (vertical && horizontal) {
   if (!diagonal && major > TrackpadConfig::left_diagonal_min) {
    if (ax > ay) b &= ~0x09;
    else if (ay > ax) b &= ~0x06;
   }
  } else if (diagonal) {
   if (vertical) b |= x > 0 ? 0x02 : 0x04;
   else if (horizontal) b |= y > 0 ? 0x01 : 0x08;
  }
 }
 const uint32_t aMap[8] = {TB_R2,TB_L2,TB_RB,TB_LB,TB_Y,TB_B,TB_X,TB_A};
 const uint32_t bMap[8] = {TB_DUP,TB_DRT,TB_DLF,TB_DDN,TB_MENU,TB_STEAM,TB_VIEW,TB_L4};
 const uint32_t cMap[8] = {TB_R4,TB_LPADC,TB_RPADC|TB_R3,TB_LPADT,TB_RPADT,0,TB_L3,0};
 for (uint8_t i = 0; i < 8; ++i) {
  if (a & (1u << i)) out.buttons |= aMap[i];
  if (b & (1u << i)) out.buttons |= bMap[i];
  if (c & (1u << i)) out.buttons |= cMap[i];
 }
 if (pad_active) out.buttons |= TB_LPADT;
 // Older SC1 reports reuse the pad-click bit for the stick when the pad is idle.
 if (!pad_active && (out.buttons & TB_LPADC)) {
  out.buttons &= ~TB_LPADC;
  out.buttons |= TB_L3;
 }
 out.lt = r[11]; out.rt = r[12];
 if ((out.buttons & (TB_VIEW|TB_MENU)) == (TB_VIEW|TB_MENU)) {
  out.buttons &= ~(TB_VIEW|TB_MENU);
  uint32_t action = 0;
  uint8_t target = 0;
  if (out.buttons & TB_A) { action = TB_A; target = MODE_SW_PRO; }
  else if (out.buttons & TB_B) { action = TB_B; target = MODE_DS4_GAME; }
  else if (out.buttons & TB_X) { action = TB_X; target = MODE_XBOX; }
  else if (out.buttons & TB_Y) { action = TB_Y; target = MODE_GAMECUBE; }
  else if (out.buttons & TB_LB) { action = TB_LB; target = MODE_PS3; }
  else if (out.buttons & TB_R4) { action = TB_R4; }
#ifdef PORT_PS4_LOG
  else if (out.buttons & TB_L4) { action = TB_L4; target = REQUEST_WEB_PAIRING; }
#endif
  out.buttons &= ~action;
#ifdef PORT_PS4_LOG
  if (target == REQUEST_WEB_PAIRING && !chord_latched) {
   // Count only consecutive observations of the full chord, not time before
   // the first report or across a missing/stale input stream.
   if (!pairing_held || elapsed_us > 100000u) {
    resetPairingHold();
    pairing_held = true;
   } else {
    pairing_hold_us += elapsed_us;
   }
   if (pairing_hold_us < 1000000u) action = 0;
  } else resetPairingHold();
#endif
  if (action && !chord_latched) {
   chord_latched = true;
   if (target) request = target;
   else { mouse_mode = !mouse_mode; resetMotion(); }
  }
 } else { chord_latched = false; resetPairingHold(); }
 // Drop trackball history during touch emulation so releasing the grip
 // cannot inject accumulated motion. Raw pad coordinates remain available.
 if (psTouchRightModifier(dualTouch, out.buttons)) { resetMotion(); return true; }
 if (!mouse_mode) {
  resetMotion();
  if (rt) {
   const float x = out.rpx, y = out.rpy;
   const float mag = sqrtf(x*x + y*y);
   const float radius = 32767.0f * TrackpadConfig::joystick_full_radius;
   const float gain = 32767.0f / fmaxf(radius, mag);
   out.rx = static_cast<int16_t>(lroundf(x * gain));
   out.ry = static_cast<int16_t>(lroundf(y * gain));
  }
  return true;
 }
 using namespace TrackpadConfig;
 // Reset after a long gap rather than deriving a huge delta from stale coordinates.
 if (elapsed_us > 100000u) resetMotion();
 const int16_t x = out.rpx, y = out.rpy;
 const uint16_t sequence = uint16_t(r[4]) | (uint16_t(r[5]) << 8);
 #ifndef OPENPUCK_M04C_FALLBACK
 const bool prior_touch = report_touch;
 const int16_t prior_x = report_x, prior_y = report_y;
#endif
 const bool repeated = repeatedPad(sequence, rt, x, y);
 bool motion_touch = rt;
#ifndef OPENPUCK_M04C_FALLBACK
 if (rt && prior_touch) {
  const float cx = fmaxf(-32768, fminf(32767, truncf(prior_x*.965925826f-prior_y*.258819045f)+1000))-4000;
  const float cy = fmaxf(-32768, fminf(32767, truncf(prior_x*.258819045f+prior_y*.965925826f)+1000));
  motion_touch = cx*cx+cy*cy <= 35000.0f*35000.0f;
 }
#endif
 if (motion_touch && repeated) {
  repeated_us = elapsed_us >= repeat_timeout_us ||
                repeated_us >= repeat_timeout_us-elapsed_us ?
                repeat_timeout_us : repeated_us + elapsed_us;
  if (repeated_us >= repeat_timeout_us) resetGesture();
 } else if (motion_touch) {
  const uint32_t gap = repeated_us;
  repeated_us = 0;
  if (!prev_touch || (gap && gap + elapsed_us >= repeat_timeout_us)) {
   resetGesture();
   prev_touch = true;
   prev_x = x; prev_y = y;
   pos_x = x; pos_y = y;
#ifndef OPENPUCK_M04C_FALLBACK
   kalman.update(x, y, pos_x, pos_y);
#endif
  } else {
   const uint32_t sample_us = elapsed_us + gap;
   const float dx = int32_t(x) - prev_x;
   const float dy = int32_t(y) - prev_y;
   prev_x = x; prev_y = y;
   stationary_ms = dx == 0 && dy == 0 ?
    fminf(1000.0f, stationary_ms+sample_us/1000.0f) : 0.0f;
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
   if(traceEnabled) { traceSampleUs=sample_us; traceRawVx=dx; traceRawVy=dy; }
#endif
   if (contact_age < 7) ++contact_age;
 #ifdef OPENPUCK_M04C_FALLBACK
   const float pos_alpha = -expm1f(-float(sample_us) / edge_tau_us);
   pos_x += pos_alpha*(x-pos_x);
   pos_y += pos_alpha*(y-pos_y);
 #endif
   // The observed output consumes the preceding filter state.
   if (contact_age >= 2) {
    const float ramp = (contact_age-2)/5.0f;
    #ifdef OPENPUCK_M04C_FALLBACK
    filt_dx = state_x*filter_gain*ramp;
    filt_dy = state_y*filter_gain*ramp;
    #else
    filt_dx = state_x*ramp;
    filt_dy = state_y*ramp;
    #endif
    if (pos_x*pos_x + pos_y*pos_y >= edge_radius*edge_radius) {
     const auto mean = historical();
     recordVelocity(edge_history_gain*mean.x, edge_history_gain*mean.y);
    } else {
     recordVelocity(filt_dx, filt_dy);
    }
    accumulateHaptic();
    mapMotion(sample_us);
   }
 #ifdef OPENPUCK_M04C_FALLBACK
   const float speed = sqrtf(state_x*state_x + state_y*state_y);
   const float a = filter_low + (filter_high-filter_low) *
     speed/(filter_knee+speed);
   stage_x += a*(dx-stage_x);
   stage_y += a*(dy-stage_y);
   state_x += filter_second*(stage_x-state_x);
   state_y += filter_second*(stage_y-state_y);
 #else
   float nx, ny;
   kalman.update(x, y, nx, ny);
   state_x = nx-pos_x; state_y = ny-pos_y;
   pos_x = nx; pos_y = ny;
 #endif
  }
 } else {
  if (repeated_us && repeated_us + elapsed_us >= repeat_timeout_us)
   resetGesture();
  repeated_us = 0;
  if (prev_touch) {
   prev_touch = false;
   beginCoast();
   stationary_ms = 0;
#ifndef OPENPUCK_M04C_FALLBACK
   accumulateHaptic();
  mapMotion(coast_step_us);
  } else advanceCoast(elapsed_us);
#else
  }
  advanceCoast(elapsed_us);
#endif
 }
 out.rx = stick_x;
 out.ry = stick_y;
 acc_x = stick_x;
 acc_y = stick_y;
 return true;
}

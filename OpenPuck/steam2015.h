#pragma once
#include "triton.h"
#include "trackpad_config.h"
#include "motion_kalman.h"
struct Steam2015Decoder {
 bool mouse_mode = true, chord_latched = false;
 bool pairing_held = false;
 uint32_t pairing_hold_us = 0;
 void resetPairingHold() { pairing_held = false; pairing_hold_us = 0; }
 // Track report identity separately from the lifetime of a gesture.
 bool report_seen = false, report_counter_active = false;
 bool report_touch = false;
 uint16_t report_seq = 0;
 int16_t report_x = 0, report_y = 0;
 uint32_t repeated_us = 0;
 bool repeatedPad(uint16_t seq, bool touch, int16_t x, int16_t y);
 void resetGesture();
 #if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
 bool traceEnabled=false;
 uint32_t traceSampleUs=0;
 float traceRawVx=0, traceRawVy=0;
#endif
 MotionKalman kalman;
 bool prev_touch = false;
 int16_t prev_x = 0, prev_y = 0;
 float stationary_ms = 0;
 float hapticTravel = 0;
 bool motionPulse = false;
 void accumulateHaptic();
 float acc_x = 0, acc_y = 0, filt_dx = 0, filt_dy = 0;
 float stage_x = 0, stage_y = 0, state_x = 0, state_y = 0;
 float pos_x = 0, pos_y = 0;
 unsigned contact_age = 0;
 struct MotionSample { float x, y; };
 MotionSample history[TrackpadConfig::launch_history_capacity] = {};
 unsigned history_head = 0, history_count = 0;
 float coast_start_speed = 0;
 uint32_t coast_elapsed_us = 0;
 int16_t stick_x = 0, stick_y = 0;
 void recordVelocity(float x, float y);
 MotionSample historical() const;
 void beginCoast();
 void advanceCoast(uint32_t us);
 void mapMotion(uint32_t us);
 int16_t left_stick_x = 0, left_stick_y = 0;
 int16_t left_pad_x = 0, left_pad_y = 0;
 bool left_pad_sample = false;
 void resetLeftAxes();
 void resetMotion();
 uint32_t hapticSpeed() const;
 // Returns false for truncated or non-input packets. Mode request 0 = none.
 bool decode(const uint8_t *r, uint16_t len, PuckInput &out, uint8_t &mode_request,
             uint32_t elapsed_us = 8000, uint8_t dualTouch = false);
};

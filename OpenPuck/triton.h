// Shared OpenPuck input vocabulary; populated by steam2015.cpp, not SC2 RF.
#pragma once
#include <stdint.h>


enum PsTouchMode : uint8_t { PS_TOUCH_SINGLE = 0, PS_TOUCH_SHARED = 1, PS_TOUCH_SEPARATE = 2, PS_TOUCH_CROSSED = 3 };

// ---- Triton button masks (the 32-bit field at rep[2..5]) ----
#define TB_A 0x1u
#define TB_B 0x2u
#define TB_X 0x4u
#define TB_Y 0x8u
#define TB_QAM 0x10u
#define TB_R3 0x20u
// TB_VIEW / TB_MENU are named BACKWARDS with respect to the physical buttons: TB_VIEW is the Start-side
// button (Xbox Start / Switch +, Options on PlayStation) and TB_MENU is the Select-side one (Xbox Back /
// Switch -, Create/Share). Every hardware-verified mode maps them that way (mode_xinput, mode_switch_pro,
// psShouldersByte); reading the names literally swaps Start and Select on the host.
#define TB_VIEW 0x40u
#define TB_R4 0x80u
#define TB_R5 0x100u
#define TB_RB 0x200u
#define TB_DDN 0x400u
#define TB_DRT 0x800u
#define TB_DLF 0x1000u
#define TB_DUP 0x2000u
#define TB_MENU 0x4000u
#define TB_L3 0x8000u
#define TB_STEAM 0x10000u
#define TB_L4 0x20000u
#define TB_L5 0x40000u
#define TB_LB 0x80000u
#define TB_RPADT 0x200000u
#define TB_RPADC 0x400000u
#define TB_LPADT 0x2000000u
#define TB_LPADC 0x4000000u
// Trigger full-pull / click bits (the controller sets these at a full ZL/ZR pull; also the target of a back-
// paddle / QAM remap to LT/RT). psShouldersByte / the Switch builders already read these as L2/R2 / ZL/ZR.
#define TB_R2 0x800000u
#define TB_L2 0x8000000u

// Virtual PS targets, settable ONLY via a back-paddle/QAM remap (psOrBackCode / tritonFromCode), never by the
// controller itself. They live on bits 30/31 -- the only bits the SC2 0x45 report does NOT use (see PROTOCOL.md
// §8.1; bits 0..29 are all real). They originally aliased 0x00100000 (right stick touch) and 0x01000000 (left
// stick touch), so merely RESTING a thumb on a capacitive stick fired the DualSense trackpad-click / mute.
inline bool psTouchSeparateGrips(uint8_t mode)
{
 return mode == PS_TOUCH_SEPARATE || mode == PS_TOUCH_CROSSED;
}
inline bool psTouchRightModifier(uint8_t mode, uint32_t buttons)
{
 return mode != PS_TOUCH_SINGLE &&
        (buttons & (mode == PS_TOUCH_CROSSED ? TB_L4 : TB_R4));
}

#define TB_TOUCH 0x40000000u // PS touchpad click
#define TB_MUTE 0x80000000u // PS5 mute

// all four back paddles held -> mode-switch chord guard
#define CHORD_BACK4 (TB_R4 | TB_L4 | TB_R5 | TB_L5)

// analog-trigger fraction (of 0xFF) at which digital ZL/ZR (Switch) etc. trip
#define SW_TRIG_ON 25

struct PuckInput {
	// raw Triton buttons (TB_*); per-mode builders apply their own chord masking
	uint32_t buttons;
	int16_t lx, ly, rx, ry; // sticks (int16, center 0)
	uint8_t lt, rt; // triggers 0..255
	int16_t lpx, lpy, rpx, rpy; // left / right trackpad coords (int16)
	int16_t ax, ay, az; // accelerometer: 16384 counts/g
	int16_t gx, gy, gz; // gyroscope: 32768 counts/2000 deg/s

	// Pico arrival timestamp (microseconds); SC1 state reports lack a sensor timestamp.
	uint32_t imuTimestampUs;
	uint8_t batteryPercent = 0xff; // no valid wireless status yet
};
#include "bonds.h" // NSLOT
extern PuckInput g_in[NSLOT];

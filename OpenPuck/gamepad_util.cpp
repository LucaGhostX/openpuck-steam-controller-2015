// Motion protocol references: SDL, DsHidMini and RPCS3.
// Independent conversion and touch mapping; see NOTICE.md and README.md.
#include "gamepad_util.h"
#include "triton.h"
#include "imu_wire.h"
#include "config.h"
#include "haptics.h"
#include "bonds.h"
#include <math.h>

PsImuFrame psImuFromSteam(const PuckInput &in)
{
	PsImuFrame out = { sonyGyro(in.gx), sonyGyro(in.gz), sonyGyro(imuNegate(in.gy)),
			   sonyAccel(in.ax), sonyAccel(in.az), sonyAccel(imuNegate(in.ay)) };
	return out;
}

uint8_t g_psDualTouch = PS_TOUCH_SINGLE;
static bool g_psPadClickDown[NSLOT] = {};
static unsigned long g_psPadClickReplyMs[NSLOT] = {};

void psPadClickEdge(uint8_t slot, bool pressed)
{
	if (slot >= NSLOT)
		return;
	const unsigned long replyMs = g_connReplyMs[slot];
	const bool linkUp = hapticLinkUp(slot);
	if (!linkUp ||
	    (g_psPadClickReplyMs[slot] && replyMs &&
	     (unsigned long)(replyMs - g_psPadClickReplyMs[slot]) >= 300u))
		g_psPadClickDown[slot] = false;
	if (replyMs)
		g_psPadClickReplyMs[slot] = replyMs;
	if (!linkUp)
		return;
	bool rising = pressed && !g_psPadClickDown[slot];
	g_psPadClickDown[slot] = pressed;
	if (!rising || !g_padHaptics || haptic82Blocked(slot))
		return;
	static const uint8_t click[3] = { 0x01, 0x01, 0xF7 };
	relayEnqueue(0x82, click, sizeof click, true, slot);
}

void psNeutralCalib(uint8_t *buf)
{
	// Payload offsets = kernel buf[] index minus 1. buf[0..5] gyro bias stays zero (caller memset). Symmetric
	// ranges -> non-zero divisors on the host. 16000 counts per 1000 deg/s
	// matches the raw output scale, including SDL's uncalibrated fallback.
	le16(buf + 6, 16000);
	le16(buf + 8, -16000); // gyro pitch +/-
	le16(buf + 10, 16000);
	le16(buf + 12, -16000); // gyro yaw +/-
	le16(buf + 14, 16000);
	le16(buf + 16, -16000); // gyro roll +/-
	le16(buf + 18, 1000);
	le16(buf + 20, 1000); // gyro speed +/- (sum != 0)
	le16(buf + 22, 8192);
	le16(buf + 24, -8192); // accel X +/-
	le16(buf + 26, 8192);
	le16(buf + 28, -8192); // accel Y +/-
	le16(buf + 30, 8192);
	le16(buf + 32, -8192); // accel Z +/-
}

uint8_t swStick(int16_t v, bool invert)
{
	int32_t a = 0x80 + (invert ? -((int32_t)v >> 8) : ((int32_t)v >> 8));
	if (a < 0)
		a = 0;
	if (a > 255)
		a = 255;
	return (uint8_t)a;
}

// Pick whichever of the two sources is deflected further from center, keeping its sign. -32768 has no
// positive twin in int16, so clamp its magnitude to 32767 before comparing -- otherwise the negation
// overflows and a full-left stick would lose to anything.
static inline int16_t strongerAxis(int16_t a, int16_t b)
{
	int32_t ma = (a == -32768) ? 32767 : (a < 0 ? -(int32_t)a : (int32_t)a);
	int32_t mb = (b == -32768) ? 32767 : (b < 0 ? -(int32_t)b : (int32_t)b);
	return (ma >= mb) ? a : b;
}

void padStickBlend(uint32_t b, int16_t lpx, int16_t lpy, int16_t rpx,
		   int16_t rpy, int16_t *lx, int16_t *ly, int16_t *rx,
		   int16_t *ry)
{
	// pad index 0 = left pad, 1 = right pad; both share the same s16, center-0 coordinate space as the sticks
	const int16_t px[2] = { lpx, rpx };
	const int16_t py[2] = { lpy, rpy };
	const bool touch[2] = { (b & TB_LPADT) != 0, (b & TB_RPADT) != 0 };
	for (int pad = 0; pad < 2; pad++) {
		int16_t *sx, *sy;
		if (g_padStick[pad] == PS_LEFT) {
			sx = lx;
			sy = ly;
		} else if (g_padStick[pad] == PS_RIGHT) {
			sx = rx;
			sy = ry;
		} else
			continue;
		// An untouched pad contributes NOTHING rather than forcing center, so the physical
		// stick keeps working while the pad is idle. (No touch means no pad value that could
		// get stuck on the axis after a release.)
		if (!touch[pad])
			continue;
		// Both sources live: send whichever is pushed further, per axis, sign preserved.
		*sx = strongerAxis(*sx, px[pad]);
		*sy = strongerAxis(*sy, py[pad]);
	}
}

void slotSticks(uint8_t slot, int16_t *lx, int16_t *ly, int16_t *rx,
		int16_t *ry)
{
	const PuckInput &in = g_in[slot];
	*lx = in.lx;
	*ly = in.ly;
	*rx = in.rx;
	*ry = in.ry;
	padStickBlend(in.buttons, in.lpx, in.lpy, in.rpx, in.rpy, lx, ly, rx,
		      ry);
}

// Map Steam trackpad s16 coords into a 0..max axis (centered touch -> mid-range).
uint16_t padNormU16(int16_t v, uint16_t maxv)
{
	int32_t t = ((int32_t)v + 32768);
	if (t < 0)
		t = 0;
	if (t > 65535)
		t = 65535;
	return (uint16_t)((t * (int32_t)maxv) / 65535);
}
uint16_t touchHalfX(int16_t v, bool rightHalf)
{
	uint16_t halfMax = TOUCH_PAD_W / 2 - 1;
	uint16_t x = padNormU16(v, halfMax);
	return rightHalf ? (uint16_t)(TOUCH_PAD_W / 2 + x) : x;
}
uint16_t touchYInv(int16_t v, uint16_t height)
{
	uint16_t maxy = height - 1;
	return (uint16_t)(maxy - padNormU16(v, maxy));
}
void touchPackPoint(uint8_t *base, int finger, bool touch, uint16_t x,
		    uint16_t y)
{
	uint8_t *f = base + finger * 4;
	if (!touch) {
		f[0] = 0x80;
		f[1] = 0;
		f[2] = 0;
		f[3] = 0;
		return;
	}
	f[0] = (uint8_t)(finger & 0x7F);
	f[1] = (uint8_t)(x & 0xFF);
	f[2] = (uint8_t)(((x >> 8) & 0x0F) | ((y & 0x0F) << 4));
	f[3] = (uint8_t)((y >> 4) & 0xFF);
}
void touchPackPads(uint8_t *pts, bool lTouch, bool rTouch, uint16_t lx,
		   uint16_t ly, uint16_t rx, uint16_t ry)
{
	touchPackPoint(pts, 0, false, 0, 0);
	touchPackPoint(pts, 1, false, 0, 0);
	if (lTouch && rTouch) {
		touchPackPoint(pts, 0, true, lx, ly);
		touchPackPoint(pts, 1, true, rx, ry);
	} else if (lTouch) {
		touchPackPoint(pts, 0, true, lx, ly);
	} else if (rTouch) {
		touchPackPoint(pts, 0, true, rx, ry);
	}
}

struct TouchContactState {
	bool down;
	uint8_t id;
	uint8_t source;
	uint16_t x;
	uint16_t y;
};

static TouchContactState g_touchState[NSLOT][2] = {};

static void touchPackStatefulPoint(uint8_t stateSlot, uint8_t *base, int finger,
				   bool touch, uint8_t source, uint16_t x,
				   uint16_t y)
{
	if (stateSlot >= NSLOT || finger < 0 || finger > 1) {
		touchPackPoint(base, finger, touch, x, y);
		return;
	}
	TouchContactState &st = g_touchState[stateSlot][finger];
	if (touch) {
		if (!st.down || st.source != source) {
			st.id = (uint8_t)((st.id + 1u) & 0x7Fu);
            // Two simultaneously active contacts must have different IDs.
            const auto &other = g_touchState[stateSlot][1-finger];
            if (other.down && st.id == other.id)
                st.id = uint8_t((st.id + 1u) & 0x7Fu);
			st.source = source;
		}
		st.down = true;
		st.x = x;
		st.y = y;
	} else if (st.down) {
		st.down = false;
	}
	uint8_t *f = base + finger * 4;
	f[0] = (uint8_t)(st.id | (st.down ? 0x00u : 0x80u));
	f[1] = (uint8_t)(st.x & 0xFF);
	f[2] = (uint8_t)(((st.x >> 8) & 0x0F) | ((st.y & 0x0F) << 4));
	f[3] = (uint8_t)((st.y >> 4) & 0xFF);
}

void touchPackPadsStateful(uint8_t stateSlot, uint8_t *pts, bool lTouch,
			   bool rTouch, uint16_t lx, uint16_t ly, uint16_t rx,
			   uint16_t ry)
{
	if (lTouch && rTouch) {
		touchPackStatefulPoint(stateSlot, pts, 0, true, 1, lx, ly);
		touchPackStatefulPoint(stateSlot, pts, 1, true, 2, rx, ry);
	} else if (lTouch) {
		touchPackStatefulPoint(stateSlot, pts, 0, true, 1, lx, ly);
		touchPackStatefulPoint(stateSlot, pts, 1, false, 0, 0, 0);
	} else if (rTouch) {
		touchPackStatefulPoint(stateSlot, pts, 0, true, 2, rx, ry);
		touchPackStatefulPoint(stateSlot, pts, 1, false, 0, 0, 0);
	} else {
		touchPackStatefulPoint(stateSlot, pts, 0, false, 0, 0, 0);
		touchPackStatefulPoint(stateSlot, pts, 1, false, 0, 0, 0);
	}
}

void steamPadsToTouch(uint32_t b, uint16_t touchH, int16_t lpx, int16_t lpy,
		      int16_t rpx, int16_t rpy, uint16_t *lx, uint16_t *ly,
		      uint16_t *rx, uint16_t *ry)
{
	bool lt = (b & TB_LPADT) || (b & TB_LPADC),
	     rt = (b & TB_RPADT) || (b & TB_RPADC);
	*lx = touchHalfX(lpx, false);
	*ly = touchYInv(lpy, touchH);
	*rx = touchHalfX(rpx, true);
	*ry = touchYInv(rpy, touchH);
	if (lt && !(b & TB_LPADT)) {
		*lx = TOUCH_PAD_W / 4;
		*ly = touchH / 2;
	}
	if (rt && !(b & TB_RPADT)) {
		*rx = TOUCH_PAD_W / 4 * 3;
		*ry = touchH / 2;
	}
}

// Map g_back[] paddle code -> Steam button flags (same codes as codeToXB / codeToSwitch).
static void psOrBackCode(uint32_t *b, uint8_t c)
{
	switch (c) {
	case 1:
		*b |= TB_A;
		break;
	case 2:
		*b |= TB_B;
		break;
	case 3:
		*b |= TB_X;
		break;
	case 4:
		*b |= TB_Y;
		break;
	case 5:
		*b |= TB_LB;
		break;
	case 6:
		*b |= TB_RB;
		break;
	case 7:
		*b |= TB_L3;
		break;
	case 8:
		*b |= TB_R3;
		break;
	case 9:
		*b |= TB_VIEW;
		break;
	case 10:
		*b |= TB_MENU;
		break;
	case 11:
		*b |= TB_STEAM;
		break;
	case 12:
		*b |= TB_DUP;
		break;
	case 13:
		*b |= TB_DDN;
		break;
	case 14:
		*b |= TB_DLF;
		break;
	case 15:
		*b |= TB_DRT;
		break;
	case 16:
		*b |= TB_TOUCH;
		break;
	case 17:
		*b |= TB_MUTE;
		break;
	case 19:
		*b |= TB_L2; // left trigger (L2)
		break;
	case 20:
		*b |= TB_R2; // right trigger (R2)
		break;
	default:
		break;
	}
}
uint32_t psButtonsFromSteam(uint32_t raw)
{
	uint32_t b = raw;
	if (g_qamMap && (b & TB_QAM)) {
		b &= ~(uint32_t)TB_QAM;
		psOrBackCode(&b, g_qamMap);
	}
	if ((b & CHORD_BACK4) == CHORD_BACK4)
		b &= ~(uint32_t)(TB_A | TB_B | TB_X | TB_Y | TB_DUP | TB_DDN |
				 TB_DLF | TB_DRT);
	if (b & TB_L4)
		psOrBackCode(&b, g_back[0]);
	if (b & TB_R4)
		psOrBackCode(&b, g_back[1]);
	if (b & TB_L5)
		psOrBackCode(&b, g_back[2]);
	if (b & TB_R5)
		psOrBackCode(&b, g_back[3]);
	return b;
}
// Radial disk-to-square map: retain normalized angle and distance from
// center, but extend each ray to the rectangular touch surface boundary.
// This makes corners reachable at the physical circular pad's diagonals.
// Reach the full rectangle at 86% of the nominal physical radius.
// Clamp samples beyond that radius; no acceleration or inertia.
static constexpr float PS_TOUCH_ACTIVE_RADIUS = 0.86f;
static void psMapCircularPad(int16_t rawX, int16_t rawY, uint16_t height,
                             uint16_t &outX, uint16_t &outY)
{
 const float x = rawX / (rawX < 0 ? 32768.0f : 32767.0f);
 const float y = rawY / (rawY < 0 ? 32768.0f : 32767.0f);
 const float major = fmaxf(fabsf(x), fabsf(y));
 float sx = 0.0f, sy = 0.0f;
 if (major > 0.0f) {
  const float radius = fminf(1.0f, sqrtf(x*x + y*y) / PS_TOUCH_ACTIVE_RADIUS);
  sx = (x / major) * radius;
  sy = (y / major) * radius;
 }
 outX = (uint16_t)lroundf((sx + 1.0f) * 0.5f * (TOUCH_PAD_W - 1));
 outY = (uint16_t)lroundf((1.0f - sy) * 0.5f * (height - 1));
}

PsLeftTouch psLeftTouch(const PuckInput &in, uint16_t height)
{
 PsLeftTouch out{psButtonsFromSteam(in.buttons), false, 0, 0};
 if (!(in.buttons & TB_R4))
  return out;
 out.buttons &= ~(TB_DUP | TB_DDN | TB_DLF | TB_DRT);
 const bool touching = (in.buttons & TB_LPADT) != 0;
 // A legacy SC2015 stick press may also set the left-pad click bit.
 // Without pad contact, it must never generate a Sony touch or click.
 out.contact = touching;
 if (touching) {
  if (in.buttons & TB_LPADC)
   out.buttons |= TB_TOUCH;
  psMapCircularPad(in.lpx, in.lpy, height, out.x, out.y);
 }
 return out;
}

PsTouchFrame psTouchFrame(const PuckInput &in, uint16_t height)
{
 if (g_psDualTouch == PS_TOUCH_SINGLE) {
  const auto p = psLeftTouch(in,height);
  return {p.buttons,false,p.contact,false,false,p.x,p.y,0,0};
 }
 const bool separate = psTouchSeparateGrips(g_psDualTouch);
 const bool right = psTouchRightModifier(g_psDualTouch, in.buttons);
 const bool left = separate ? bool(in.buttons & (g_psDualTouch == PS_TOUCH_CROSSED ? TB_R4 : TB_L4)) : right;
 // Shared mode keeps the existing left-grip Sony click; separate mode
 // consumes the left grip as a modifier even when no finger is on the pad.
 const uint32_t consumed = (separate ? TB_L4 : 0u) | TB_R4;
 PsTouchFrame p{psButtonsFromSteam(in.buttons & ~consumed),left || right,
                left && bool(in.buttons & TB_LPADT),
                right && bool(in.buttons & TB_RPADT),right,0,0,0,0};
 if (left) p.buttons &= ~(TB_DUP | TB_DDN | TB_DLF | TB_DRT);
 if (right) p.buttons &= ~TB_R3;
 if (p.left) psMapCircularPad(in.lpx,in.lpy,height,p.lx,p.ly);
 if (p.right) psMapCircularPad(in.rpx,in.rpy,height,p.rx,p.ry);
 if ((p.left && (in.buttons & TB_LPADC)) ||
     (p.right && (in.buttons & TB_RPADC))) p.buttons |= TB_TOUCH;
 return p;
}
void psPackTouchFrame(uint8_t slot, uint8_t *pts, const PsTouchFrame &p)
{
 if (!p.dual || slot >= NSLOT) {
  touchPackPadsStateful(slot,pts,p.left,p.right,p.lx,p.ly,p.rx,p.ry);
  return;
 }
 // Keep surviving contacts in their original slots as the other finger lifts.
 // A new lone contact starts in slot zero, as on the original controller.
 auto &s = g_touchState[slot];
 bool left[2]{}, right[2]{};
 for (int i=0;i<2;++i) {
  left[i]=s[i].down && s[i].source==1 && p.left;
  right[i]=s[i].down && s[i].source==2 && p.right;
 }
 if (p.left && !left[0] && !left[1]) left[right[0]?1:0]=true;
 if (p.right && !right[0] && !right[1]) right[left[0]?1:0]=true;
 for (int i=0;i<2;++i) {
  if (left[i]) touchPackStatefulPoint(slot,pts,i,true,1,p.lx,p.ly);
  else if (right[i]) touchPackStatefulPoint(slot,pts,i,true,2,p.rx,p.ry);
  else touchPackStatefulPoint(slot,pts,i,false,0,0,0);
 }
}

// DualSense / DS4 buttons[1]: L1..R3, Create(Share), Options(Start). The analog trigger values come from
// the per-slot `g_in[slot]` (pass lt/rt explicitly so a single shoulder byte never leaks across slots).
uint8_t psShouldersByte(uint32_t b, uint8_t lt, uint8_t rt)
{
	return ((b & TB_LB) ? 0x01 : 0) | ((b & TB_RB) ? 0x02 : 0) |
	       ((lt > SW_TRIG_ON || (b & 0x8000000u)) ? 0x04 : 0) |
	       ((rt > SW_TRIG_ON || (b & 0x800000u)) ? 0x08 : 0) |
	       // 0x10 = Create/Share, 0x20 = Options; TB_MENU/TB_VIEW are the
	       // Select/Start-side buttons respectively (see triton.h)
	       ((b & TB_MENU) ? 0x10 : 0) | ((b & TB_VIEW) ? 0x20 : 0) |
	       ((b & TB_L3) ? 0x40 : 0) | ((b & TB_R3) ? 0x80 : 0);
}
uint8_t psHatNibble(uint32_t b)
{
	bool u = b & TB_DUP, d = b & TB_DDN, l = b & TB_DLF, r = b & TB_DRT;
	if (u && r)
		return 1;
	if (r && d)
		return 3;
	if (d && l)
		return 5;
	if (l && u)
		return 7;
	if (u)
		return 0;
	if (r)
		return 2;
	if (d)
		return 4;
	if (l)
		return 6;
	return 8;
}
uint8_t psFaceNibble(uint32_t b)
{
	uint8_t f = 0;
	if (g_abSwap) {
		if (b & TB_A)
			f |= 0x40;
		if (b & TB_B)
			f |= 0x20;
		if (b & TB_X)
			f |= 0x80;
		if (b & TB_Y)
			f |= 0x10;
	} else {
		if (b & TB_A)
			f |= 0x20;
		if (b & TB_B)
			f |= 0x40;
		if (b & TB_X)
			f |= 0x10;
		if (b & TB_Y)
			f |= 0x80;
	}
	return f;
}

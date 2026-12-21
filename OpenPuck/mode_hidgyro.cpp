// DS4 protocol/descriptor provenance: GP2040-CE (MIT, including HoloPengin's
// DS4-IMU snapshot); comparison references SDL, Linux hid-playstation,
// Passing Link, dsremap, Android CTS and PS4 Developer Wiki.
// See NOTICE.md for precise adapted portions and retained original notices.
#include "battery.h"
#include "mode_hidgyro.h"
#include "imu_wire.h"
#include "triton.h"
#include "gamepad_util.h"
#include "config.h"
#include "haptics.h"
#include "bonds.h"
#include "usb_mount.h"
#include "usb_tx.h"
#include "ps4_log.h"
#include "ps4_auth.h"
#include "ps4_log_wire.h"
#include "port_irq.h"
#include <Adafruit_TinyUSB.h>
#include <Arduino.h>
#include <string.h>

HidGyroController g_hidGyroCtl;

static const uint8_t GYRO_HID_DESC[] = {
	0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0x85, 0x01, 0x09, 0x30, 0x09, 0x31,
	0x09, 0x32, 0x09, 0x35, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95,
	0x04, 0x81, 0x02, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x75, 0x04, 0x95,
	0x01, 0x81, 0x42, 0x65, 0x00, 0x05, 0x09, 0x19, 0x01, 0x29, 0x0E, 0x15,
	0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x0E, 0x81, 0x02, 0x06, 0x00, 0xFF,
	0x09, 0x20, 0x75, 0x06, 0x95, 0x01, 0x15, 0x00, 0x25, 0x7F, 0x81, 0x02,
	0x05, 0x01, 0x09, 0x33, 0x09, 0x34, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x75,
	0x08, 0x95, 0x02, 0x81, 0x02, 0x06, 0x00, 0xFF, 0x09, 0x21, 0x95, 0x36,
	0x81, 0x02, 0x85, 0x05, 0x09, 0x22, 0x95, 0x1F, 0x91, 0x02, 0x85, 0x04,
	0x09, 0x23, 0x95, 0x24, 0xB1, 0x02, 0x85, 0x02, 0x09, 0x24, 0x95, 0x24,
	0xB1, 0x02,
	// Console capability query: 47 payload bytes, excluding report ID.
	0x85, 0x03, 0x0A, 0x21, 0x27, 0x95, 0x2F, 0xB1, 0x02,
	// Advertise the existing pairing, legacy MAC and version handlers too.
	0x06, 0x02, 0xFF, 0x85, 0x12, 0x09, 0x21, 0x95, 0x0F, 0xB1, 0x02,
	0x06, 0x80, 0xFF, 0x85, 0x81, 0x09, 0x21, 0x95, 0x06, 0xB1, 0x02,
	0x85, 0xA3, 0x09, 0x43, 0x95, 0x30, 0xB1, 0x02, 0xC0
};

// GP2040-CE v0.7.12 Console-style HID declarations (MIT; NOTICE.md).
// The vendor collection is used only by the console personality.
#define DS4_FEATURE(id, usage, count) \
	0x85, id, 0x09, usage, 0x95, count, 0xB1, 0x02
static const uint8_t GYRO_DIAG_HID_DESC[] = {
	0x05, 0x01, 0x09, 0x05, 0xA1, 0x01, 0x85, 0x01, 0x09, 0x30, 0x09, 0x31,
	0x09, 0x32, 0x09, 0x35, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x75, 0x08, 0x95,
	0x04, 0x81, 0x02, 0x09, 0x39, 0x15, 0x00, 0x25, 0x07, 0x35, 0x00, 0x46,
	0x3B, 0x01, 0x65, 0x14, 0x75, 0x04, 0x95, 0x01, 0x81, 0x42, 0x65, 0x00,
	0x05, 0x09, 0x19, 0x01, 0x29, 0x0E, 0x15,
	0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x0E, 0x81, 0x02, 0x06, 0x00, 0xFF,
	0x09, 0x20, 0x75, 0x06, 0x95, 0x01, 0x15, 0x00, 0x25, 0x7F, 0x81, 0x02,
	0x05, 0x01, 0x09, 0x33, 0x09, 0x34, 0x15, 0x00, 0x26, 0xFF, 0x00, 0x75,
	0x08, 0x95, 0x02, 0x81, 0x02, 0x06, 0x00, 0xFF, 0x09, 0x21, 0x95, 0x36,
	0x81, 0x02, 0x85, 0x05, 0x09, 0x22, 0x95, 0x1F, 0x91, 0x02, 0x85, 0x03,
	0x0A, 0x21, 0x27, 0x95, 0x2F, 0xB1, 0x02,
	0x85, 0x02, 0x09, 0x24, 0x95, 0x24,
	0xB1, 0x02,
	DS4_FEATURE(0x08, 0x25, 0x03),
	DS4_FEATURE(0x10, 0x26, 0x04),
	DS4_FEATURE(0x11, 0x27, 0x02),
	0x85, 0x12, 0x06, 0x02, 0xFF, 0x09, 0x21, 0x95, 0x0F, 0xB1, 0x02,
	DS4_FEATURE(0x13, 0x22, 0x16),
	0x85, 0x14, 0x06, 0x05, 0xFF, 0x09, 0x20, 0x95, 0x10, 0xB1, 0x02,
	DS4_FEATURE(0x15, 0x21, 0x2C),
	0x06, 0x80, 0xFF,
	DS4_FEATURE(0x80, 0x20, 0x06),
	DS4_FEATURE(0x81, 0x21, 0x06),
	DS4_FEATURE(0x82, 0x22, 0x05),
	DS4_FEATURE(0x83, 0x23, 0x01),
	DS4_FEATURE(0x84, 0x24, 0x04),
	DS4_FEATURE(0x85, 0x25, 0x06),
	DS4_FEATURE(0x86, 0x26, 0x06),
	DS4_FEATURE(0x87, 0x27, 0x23),
	DS4_FEATURE(0x88, 0x28, 0x22),
	DS4_FEATURE(0x89, 0x29, 0x02),
	DS4_FEATURE(0x90, 0x30, 0x05),
	DS4_FEATURE(0x91, 0x31, 0x03),
	DS4_FEATURE(0x92, 0x32, 0x03),
	DS4_FEATURE(0x93, 0x33, 0x0C),
	DS4_FEATURE(0xA0, 0x40, 0x06),
	DS4_FEATURE(0xA1, 0x41, 0x01),
	DS4_FEATURE(0xA2, 0x42, 0x01),
	DS4_FEATURE(0xA3, 0x43, 0x30),
	DS4_FEATURE(0xA4, 0x44, 0x0D),
	DS4_FEATURE(0xA5, 0x45, 0x15),
	DS4_FEATURE(0xA6, 0x46, 0x15),
	DS4_FEATURE(0xA7, 0x4A, 0x01),
	DS4_FEATURE(0xA8, 0x4B, 0x01),
	DS4_FEATURE(0xA9, 0x4C, 0x08),
	DS4_FEATURE(0xAA, 0x4E, 0x01),
	DS4_FEATURE(0xAB, 0x4F, 0x39),
	DS4_FEATURE(0xAC, 0x50, 0x39),
	DS4_FEATURE(0xAD, 0x51, 0x0B),
	DS4_FEATURE(0xAE, 0x52, 0x01),
	DS4_FEATURE(0xAF, 0x53, 0x02),
	DS4_FEATURE(0xB0, 0x54, 0x3F),
	0xC0,
	0x06, 0xF0, 0xFF, 0x09, 0x40, 0xA1, 0x01,
	DS4_FEATURE(0xF0, 0x47, 0x3F),
	DS4_FEATURE(0xF1, 0x48, 0x3F),
	DS4_FEATURE(0xF2, 0x49, 0x0F),
	0x85, 0xF3, 0x0A, 0x01, 0x47, 0x95, 0x07, 0xB1, 0x02,
	0xC0
};
#undef DS4_FEATURE
static_assert(sizeof GYRO_DIAG_HID_DESC == 485, "PS4 Console HID descriptor size");

#define DS4_TOUCH_H 942
#define DS4_STATUS_USB 0x1B // cable + level 11 (full)
static unsigned long g_gyroLastMs[NSLOT] = { 0 };
// NSLOT HID instances: 4 DS4 gamepads on the wire, one per bond slot. The host enumerates each as a
// separate input device (hid-playstation, hid-sony, SDL, Steam Input).
static Adafruit_USBD_HID g_hidGyro[NSLOT];
static uint8_t g_diagInput[NSLOT][63];

// Per-slot MAC base: 4 distinct NICs so the host sees 4 different devices (real DS4s have unique MACs).
// OUI 0x001BDC is Sony's; vary the last byte per slot.
static const uint8_t DS4_MAC_BASE[5] = { 0x00, 0x1B, 0xDC, 0x4F, 0x55 };
static uint8_t g_ds4Mac[NSLOT][6];
static bool g_ds4MacInit = false;
static void initDs4Macs()
{
	if (g_ds4MacInit)
		return;
	for (int s = 0; s < NSLOT; s++) {
		memcpy(g_ds4Mac[s], DS4_MAC_BASE, 5);
		g_ds4Mac[s][5] = (uint8_t)(0x50 + s); // 0x50, 0x51, 0x52, 0x53
	}
	g_ds4MacInit = true;
}

// GET_FEATURE handler. Per-slot dispatch via per-instance callback (ps5Get##N passes the slot index).
// Sizes per drivers/hid/hid-playstation.c: 0x02=37, 0x12=16, 0xA3=49; legacy hid-sony MAC 0x81=7.
// 0x03 is a preliminary capability declaration, not authentication.
static uint16_t hidGyroGetCommon(uint8_t slot, uint8_t rid,
				 hid_report_type_t type, uint8_t *buf,
				 uint16_t reqlen)
{
	if (slot >= NSLOT || !buf || reqlen == 0)
		return 0;
	if (type == HID_REPORT_TYPE_INPUT &&
	    g_hidGyroCtl.consoleProfileEnabled()) {
		if (rid != 1 || reqlen < sizeof g_diagInput[slot])
			return 0;
		// Reading the cached state must not advance the report counter.
		uint32_t irq = save_and_disable_interrupts();
		memcpy(buf, g_diagInput[slot], sizeof g_diagInput[slot]);
		restore_interrupts(irq);
		return sizeof g_diagInput[slot];
	}
	if (type != HID_REPORT_TYPE_FEATURE)
		return 0;
	memset(buf, 0, reqlen);
#ifdef PORT_PS4_LOG
	if (slot==0 && g_hidGyroCtl.consoleProfileEnabled() && rid>=0xf0 && rid<=0xf3)
		return ps4AuthGet(rid,buf,reqlen);
#endif
	switch (rid) {
	case 0x02: // motion calibration (37 incl id)
		if (reqlen < 36)
			return 0;
		if (g_hidGyroCtl.consoleProfileEnabled()) {
			// GP2040-CE v0.7.12, MIT; see NOTICE.md.
			// Keep the console initialization reply separate from PC calibration.
			static constexpr uint8_t reference[36] = {
				0xfe, 0xff, 0x0e, 0x00, 0x04, 0x00, 0xd4, 0x22,
				0x2a, 0xdd, 0xbb, 0x22, 0x5e, 0xdd, 0x81, 0x22,
				0x84, 0xdd, 0x1c, 0x02, 0x1c, 0x02, 0x85, 0x1f,
				0xb0, 0xe0, 0xc6, 0x20, 0xb5, 0xe0, 0xb1, 0x20,
				0x83, 0xdf, 0x0c, 0x00
			};
			memcpy(buf, reference, sizeof reference);
		} else {
			psNeutralCalib(buf);
		}
		return 36;
	case 0x03: // controller capabilities (48 including ID)
		if (reqlen < 47)
			return 0;
		// Observed definition header from the reference profile. Remaining
		// fields describe our own implementation, not a captured device blob.
		buf[0] = 0x21;
		buf[1] = 0x27;
		buf[2] = 0x04;
		buf[3] = 0x42; // motion + touchpad; no lightbar/rumble yet
		if (g_hidGyroCtl.consoleProfileEnabled()) {
			// Console definition: ordinary gamepad, with motion and touch.
			buf[3] |= 0x01;
			buf[5] = 0x2c;
			buf[6] = 0x56;
			buf[17] = 0x0d;
			buf[18] = 0x0d;
		}
		buf[4] = 0; // ordinary gamepad
		// SDL's public capabilities parser defines these scale fields.
		le16(buf + 9, 1);
		le16(buf + 11, 16); // gyro counts per degree/s
		le16(buf + 13, 1);
		le16(buf + 15, 8192); // accel counts per g
		return 47;
	case 0x12: // pairing info / MAC, hid-playstation (16 incl id)
		if (reqlen < 15)
			return 0;
		memcpy(buf, g_ds4Mac[slot], 6);
		return 15;
	case 0x81: // MAC, legacy hid-sony USB (7 incl id)
		if (reqlen < 6)
			return 0;
		memcpy(buf, g_ds4Mac[slot], 6);
		return 6;
	case 0xA3: // firmware / hardware info (49 incl id)
		if (reqlen < 48)
			return 0;
		// Public GP2040-CE version-report wire values, not firmware or keys.
		// Use the complete known metadata shape for the PS4 recognition test.
		memcpy(buf, "Jun  9 2017", 11);
		memcpy(buf + 16, "12:36:41", 8);
		buf[33] = 1;
		le16(buf + 34, 0xB408); // hardware version
		buf[36] = 1;
		le16(buf + 40, 0xA007); // firmware version
		le16(buf + 42, 0x2010);
		buf[45] = 0xA0;
		buf[46] = 2;
		return 48;
	default:
		return 0;
	}
}
static void hidGyroSetCommon(uint8_t slot, uint8_t rid, hid_report_type_t type,
			     uint8_t const *b, uint16_t n)
{
 #ifdef PORT_PS4_LOG
 if(slot==0 && type==HID_REPORT_TYPE_FEATURE && g_hidGyroCtl.consoleProfileEnabled() && rid==0xf0) {
  if(n==64 && b && b[0]==rid) { ++b; --n; }
  ps4AuthSet(rid,b,n); return;
 }
 #endif
	if (type != HID_REPORT_TYPE_OUTPUT || n < 1)
		return;
	uint8_t id;
	const uint8_t *p;
	uint16_t pn;
	if (rid == 0) {
		id = b[0];
		p = b + 1;
		pn = (uint16_t)(n - 1);
	} else {
		id = rid;
		p = b;
		pn = n;
	}
	// DS4 USB effects: report 0x05, magic at byte 0, effects block starts at byte 3.
	if (id != 0x05 || pn < 5)
		return;
	// `slot` is the USB slot the report arrived on -> route rumble to its mapped bond slot.
	int bond = (slot < NSLOT) ? g_usbToBond[slot] : -1;
	if (bond < 0)
		return;
	hapticSteamRumble((uint16_t)p[4] * 257u, (uint16_t)p[3] * 257u,
			  (uint8_t)bond); // DS4: left=low, right=high
}
static bool detailedAuthLog(uint8_t rid,hid_report_type_t type)
{
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
 return !(ps4AuthEnabled() && type==HID_REPORT_TYPE_FEATURE && rid>=0xf0 && rid<=0xf3);
#else
 (void)rid; (void)type; return true;
#endif
}
// Per-slot callback trampolines -- the Adafruit HID class has ONE _get/_set pair shared across instances,
// and the lib's tud_hid_*_cb doesn't pass the interface index to the user callback. Generate a
// per-instance trampoline that closes over the slot index, matching the pattern in puck_hid.cpp.
#define HIDGYROCB(N)                                                  \
	static uint16_t hidGyroGet##N(uint8_t r, hid_report_type_t t, \
				      uint8_t *bf, uint16_t rl)       \
	{                                                             \
		uint16_t n = hidGyroGetCommon(N, r, t, bf, rl);       \
        if(detailedAuthLog(r,t) || !n) ps4LogEvent(pslog::Get, r, t, rl, n);                 \
        return n;                                             \
	}                                                             \
	static void hidGyroSet##N(uint8_t r, hid_report_type_t t,     \
				  uint8_t const *b, uint16_t n)       \
	{                                                             \
		if(detailedAuthLog(r,t)) ps4LogEvent(pslog::Set, r ? r : (n && b ? b[0] : 0), t, n); \
        hidGyroSetCommon(N, r, t, b, n);                      \
	}
// clang-format off
HIDGYROCB(0)
HIDGYROCB(1)
HIDGYROCB(2)
HIDGYROCB(3)
// clang-format on
typedef uint16_t (*ds4_getcb_t)(uint8_t, hid_report_type_t, uint8_t *,
				uint16_t);
typedef void (*ds4_setcb_t)(uint8_t, hid_report_type_t, uint8_t const *,
			    uint16_t);
static ds4_getcb_t const DS4_GETCB[NSLOT] = { hidGyroGet0, hidGyroGet1,
					      hidGyroGet2, hidGyroGet3 };
static ds4_setcb_t const DS4_SETCB[NSLOT] = { hidGyroSet0, hidGyroSet1,
					      hidGyroSet2, hidGyroSet3 };

// usbSlot drives the per-HID counters; slot (bond) is the controller whose decoded input feeds the report.
static void hidGyroBuild(uint8_t usbSlot, uint8_t slot, uint8_t out[63])
{
	const PsTouchFrame touch = psTouchFrame(g_in[slot], DS4_TOUCH_H);
	uint32_t b = touch.buttons;
	psPadClickEdge(slot, (b & (TB_LPADC | TB_RPADC)) != 0);
	memset(out, 0, 63);
	int16_t lx, ly, rx, ry;
	slotSticks(slot, &lx, &ly, &rx, &ry);
	if (touch.rightModifier) rx = ry = 0;
	out[0] = swStick(lx, false);
	out[1] = swStick(ly, true);
	out[2] = swStick(rx, false);
	out[3] = swStick(ry, true);
	out[4] = psHatNibble(b) | psFaceNibble(b);
	out[5] = psShouldersByte(b, g_in[slot].lt, g_in[slot].rt);
	static uint8_t ctr[NSLOT] = { 0 };
	// DS4 report sequence occupies bits 2–7, above PS and touchpad click.
	out[6] = ((ctr[usbSlot]++ & 0x3F) << 2) |
		 ((b & TB_TOUCH) ? 0x02 : 0) |
		 ((b & TB_STEAM) ? 0x01 : 0);
	out[7] = g_in[slot].lt;
	out[8] = g_in[slot].rt;
	const uint16_t sensorTicks = ds4SensorTicks(g_in[slot].imuTimestampUs);
	le16(out + 9, sensorTicks);
	PsImuFrame imu = psImuFromSteam(g_in[slot]);
	le16(out + 12, imu.gx);
	le16(out + 14, imu.gy);
	le16(out + 16, imu.gz);
	le16(out + 18, imu.ax);
	le16(out + 20, imu.ay);
	le16(out + 22, imu.az);
	out[29] = battery::ds4(g_in[slot].batteryPercent);
	// Send an explicit inactive contact on release as well as active frames.
	static uint8_t tstamp[NSLOT] = { 0 };
	out[32] = 1;
	out[33] = tstamp[usbSlot]++;
	psPackTouchFrame(slot, out + 34, touch);
}

// Dynamic-mount mode: begin() is unused (setup() calls beginPool()+usbReenumerate instead).
void HidGyroController::begin()
{
}
// HID budget: clean DS4 (MODE_DS4_GAME) has no wake mouse; normal HIDGYRO keeps it (1 HID).
uint8_t HidGyroController::maxSlots() const
{
	return 1;
}
void HidGyroController::usbIdentity()
{
	TinyUSBDevice.setID(0x054C, 0x05C4);
	TinyUSBDevice.setVersion(0x0200);
	TinyUSBDevice.setDeviceVersion(0x0120);
	TinyUSBDevice.setManufacturerDescriptor("Sony Computer Entertainment");
	TinyUSBDevice.setProductDescriptor("Wireless Controller");
	if (consoleProfileEnabled()) {
		// GP2040-CE Console uses a third-party USB identity.
		TinyUSBDevice.setID(0x1532, 0x0401);
		TinyUSBDevice.setManufacturerDescriptor("OpenPuck");
		TinyUSBDevice.setProductDescriptor("OpenPuck PS4 Console");
		// The console reference does not advertise a USB serial string.
		// Like XInput, modify TinyUSB backing storage while detached.
		TinyUSBDevice.setDeviceVersion(0x0100);
		auto *device = (tusb_desc_device_t *)tud_descriptor_device_cb();
		device->iSerialNumber = 0;
	}
}
void HidGyroController::beginPool()
{
	initDs4Macs();
	uint8_t pool = maxSlots();
	for (uint8_t s = 0; s < pool; s++) {
		const bool console = consoleProfileEnabled();
		g_hidGyro[s].enableOutEndpoint(true);
		g_hidGyro[s].setReportCallback(DS4_GETCB[s], DS4_SETCB[s]);
		if (console) {
			// Neutral reply before the first streamed input is ready.
			uint8_t *p = g_diagInput[s];
			memset(p, 0, sizeof g_diagInput[s]);
			memset(p, 0x80, 4);
			p[4] = 8;
			p[29] = DS4_STATUS_USB;
			p[32] = 1;
			p[34] = p[38] = 0x80;
			g_hidGyro[s].setReportDescriptor(GYRO_DIAG_HID_DESC,
						 sizeof GYRO_DIAG_HID_DESC);
		} else {
			g_hidGyro[s].setReportDescriptor(GYRO_HID_DESC,
						 sizeof GYRO_HID_DESC);
		}
		g_hidGyro[s].setPollInterval(1);
		g_hidGyro[s].begin();
	}
}
void HidGyroController::mountSlots(uint8_t k)
{
	for (uint8_t u = 0; u < k; u++)
		TinyUSBDevice.addInterface(g_hidGyro[u]);
}
void HidGyroController::task()
{
	for (uint8_t u = 0; u < g_usbMountCount; u++) {
		if (!g_hidGyro[u].ready())
			continue;
		if (millis() - g_gyroLastMs[u] < USB_STREAM_MS)
			continue;
		int bond = g_usbToBond[u];
		if (bond < 0)
			continue;
		g_gyroLastMs[u] = millis();
		uint8_t p[63];
		hidGyroBuild(u, (uint8_t)bond, p);
		if (consoleProfileEnabled()) {
			uint32_t irq = save_and_disable_interrupts();
			memcpy(g_diagInput[u], p, sizeof p);
			restore_interrupts(irq);
		}
		usbTxHid(&g_hidGyro[u], 0x01, p, sizeof p);
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
        ps4LogInputQueued((p[6] & 1u) != 0);
        static bool first = true;
        if (first) { first = false; ps4LogEvent(pslog::Input, 1, 0, sizeof p); }
#endif
	}
}

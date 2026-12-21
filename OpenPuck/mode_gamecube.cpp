// GameCube adapter protocol and mapping from Luca's independent profile 7;
// see NOTICE.md.
// New implementation against OpenPuck PuckInput and Adafruit TinyUSB.
#include "mode_gamecube.h"
#include "bonds.h"
#include "usb_tx.h"
#include <Adafruit_TinyUSB.h>
#include <Arduino.h>
#include <string.h>

GameCubeController g_gamecubeCtl;
static const uint8_t GC_HID_DESC[] = {
    0x05, 0x01,        // Usage Page (Generic Desktop Ctrls)
    0x09, 0x05,        // Usage (Game Pad)
    0xA1, 0x01,        // Collection (Application)
    0x85, 0x21,        //   Report ID (0x21)
    0x15, 0x00,        //   Logical Minimum (0)
    0x26, 0xFF, 0x00,  //   Logical Maximum (255)
    0x75, 0x08,        //   Report Size (8)
    0x95, 0x01,        //   Report Count (1)
    0x09, 0x01,        //   Usage (Pointer - Header/Type 0x10)
    0x81, 0x02,        //   Input (Data,Var,Abs)
    0x05, 0x09,        //   Usage Page (Button)
    0x19, 0x01,        //   Usage Minimum (0x01)
    0x29, 0x10,        //   Usage Maximum (0x10 - 16 buttons)
    0x15, 0x00,        //   Logical Minimum (0)
    0x25, 0x01,        //   Logical Maximum (1)
    0x75, 0x01,        //   Report Size (1)
    0x95, 0x10,        //   Report Count (16)
    0x81, 0x02,        //   Input (Data,Var,Abs)
    0x05, 0x01,        //   Usage Page (Generic Desktop Ctrls)
    0x09, 0x30,        //   Usage (X - Main Stick X)
    0x09, 0x31,        //   Usage (Y - Main Stick Y)
    0x09, 0x32,        //   Usage (Z - C-Stick X)
    0x09, 0x35,        //   Usage (Rz - C-Stick Y)
    0x09, 0x33,        //   Usage (Rx - L Trigger)
    0x09, 0x34,        //   Usage (Ry - R Trigger)
    0x15, 0x00,        //   Logical Minimum (0)
    0x26, 0xFF, 0x00,  //   Logical Maximum (255)
    0x75, 0x08,        //   Report Size (8)
    0x95, 0x06,        //   Report Count (6)
    0x81, 0x02,        //   Input (Data,Var,Abs)
    0x06, 0x00, 0xFF,  //   Usage Page (Vendor Defined 0xFF00)
    0x09, 0x20,        //   Usage (0x20 - 27 bytes remaining for Ports 2, 3, 4)
    0x75, 0x08,        //   Report Size (8)
    0x95, 0x1B,        //   Report Count (27)
    0x81, 0x02,        //   Input (Data,Var,Abs)
    0x09, 0x21,        //   Usage (0x21 - Output Rumble Command)
    0x75, 0x08,        //   Report Size (8)
    0x95, 0x05,        //   Report Count (5)
    0x91, 0x02,        //   Output (Data,Var,Abs)
    0xC0               // End Collection
};

// Register exactly one HID interface at cold boot. The working old profile
// uses OUT 0x02, IN 0x81, 37-byte packets and a 1 ms polling interval.
// A local subclass changes only this profile's descriptor; no library patch.
class GameCubeHid : public Adafruit_USBD_HID {
public:
 uint16_t getInterfaceDescriptor(uint8_t, uint8_t *buf, uint16_t size) override
 {
  constexpr uint16_t len = 32;
  if (!buf) return len;
  if (size < len) return 0;
  const uint8_t itf = TinyUSBDevice.allocInterface(1);
  const uint8_t in = TinyUSBDevice.allocEndpoint(TUSB_DIR_IN);
  // The adapter uses endpoint number 2 for OUT, not the default number 1.
  (void)TinyUSBDevice.allocEndpoint(TUSB_DIR_OUT);
  const uint8_t out = TinyUSBDevice.allocEndpoint(TUSB_DIR_OUT);
  if (itf != 0 || in != 0x81 || out != 0x02) return 0;
  const uint8_t d[] = {
   9, 4, itf, 0, 2, 3, 0, 0, 0, // interface, HID, no boot protocol
   9, 0x21, 0x11, 0x01, 0, 1, 0x22,
   uint8_t(sizeof GC_HID_DESC), uint8_t(sizeof GC_HID_DESC >> 8),
   7, 5, out, 3, GC_PACKET_SIZE, 0, 1,
   7, 5, in, 3, GC_PACKET_SIZE, 0, 1
  };
  static_assert(sizeof d == len, "GameCube HID interface length");
  memcpy(buf, d, len);
  return len;
 }
};
static GameCubeHid gcHid;
static bool gcRegistered;
static uint32_t lastMs;

static uint8_t axisByte(int16_t v)
{
 // Both Y axes are up-positive in PuckInput and GameCube.
 return uint8_t((int32_t(v) + 32768) / 256);
}
void gamecubeBuildReport(const PuckInput &input, uint8_t (&out)[GC_PAYLOAD_SIZE], bool swap)
{
 memset(out, 0, sizeof out);
 const uint32_t b = input.buttons;
 out[0] = 0x10; // Port 1 always present, matching the old working profile.
 // A/B and X/Y swapped, matching the physical Nintendo layout.
 if (b & (swap ? TB_B : TB_A)) out[1] |= 0x01;
 if (b & (swap ? TB_A : TB_B)) out[1] |= 0x02;
 if (b & (swap ? TB_Y : TB_X)) out[1] |= 0x04;
 if (b & (swap ? TB_X : TB_Y)) out[1] |= 0x08;
 if (b & TB_DLF) out[1] |= 0x10;
 if (b & TB_DRT) out[1] |= 0x20;
 if (b & TB_DDN) out[1] |= 0x40;
 if (b & TB_DUP) out[1] |= 0x80;
 if (b & (TB_VIEW | TB_MENU)) out[2] |= 0x01;
 if (b & (TB_LB | TB_RB)) out[2] |= 0x02;
 // A partial analog pull must not synthesize a digital trigger click.
 if (b & TB_R2) out[2] |= 0x04;
 if (b & TB_L2) out[2] |= 0x08;
 out[3] = axisByte(input.lx);
 out[4] = axisByte(input.ly);
 out[5] = axisByte(input.rx);
 out[6] = axisByte(input.ry);
 out[7] = input.lt;
 out[8] = input.rt;
 // Ports 2-4 remain zero (disconnected).
}

// Match the old firmware: accept host OUT traffic (including 0x13) and keep
// streaming unconditionally. 0x11 rumble is acknowledged but not acted on yet.
static void gcSetReport(uint8_t, hid_report_type_t, const uint8_t *, uint16_t) {}

void GameCubeController::begin()
{
 TinyUSBDevice.setID(0x057E, 0x0337);
 TinyUSBDevice.setVersion(0x0200);
 TinyUSBDevice.setDeviceVersion(0x0200);
 TinyUSBDevice.setManufacturerDescriptor("Nintendo");
 TinyUSBDevice.setProductDescriptor("Wii U GameCube Adapter");
 TinyUSBDevice.setConfigurationAttribute(0x80);
 TinyUSBDevice.setConfigurationMaxPower(500);
 gcHid.setReportDescriptor(GC_HID_DESC, sizeof GC_HID_DESC);
 gcHid.enableOutEndpoint(true);
 gcHid.setPollInterval(1);
 gcHid.setReportCallback(nullptr, gcSetReport);
 gcRegistered = gcHid.begin();
}
void GameCubeController::task()
{
 if (!gcRegistered || !gcHid.ready()) return;
 const uint32_t now = millis();
 if (uint32_t(now - lastMs) < 1u) return;
 lastMs = now;
 uint8_t payload[GC_PAYLOAD_SIZE];
 gamecubeBuildReport(g_slot[0].used ? g_in[0] : PuckInput{}, payload, swap);
 // TinyUSB prepends the ID once: 36-byte payload -> 37-byte wire report.
 usbTxHid(&gcHid, GC_REPORT_ID, payload, sizeof payload);
}

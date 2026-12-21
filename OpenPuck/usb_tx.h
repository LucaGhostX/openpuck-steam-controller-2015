// Queue device-to-host HID reports for the RP2040 loop-context USB pump.
#pragma once
#include <stdint.h>

class Adafruit_USBD_HID;

// Copy a report into the destination ring. On overflow, discard the oldest
// queued report in favor of the newest state. Payload length is capped at 64 B.
void usbTxHid(Adafruit_USBD_HID *hid, uint8_t rid, const void *data,
	      uint16_t len);

// Kept for call-site stability; no longer does anything (the drain runs from loop() via usbTxPump). Call once.
void usbTxBegin(void);

// Drain HID rings and registered non-HID callbacks from loop context.
void usbTxPump(void);

// Drain pending HID reports (one ready report per destination per call). Internal -- called by usbTxPump().
void usbTxDrain(void);

// Upstream compatibility hooks; no-op on RP2040.
void usbTxBoost(void);
void usbTxUnboost(void);

// Register a non-HID drain callback during setup. Callbacks run from
// usbTxPump(); capacity is fixed.
typedef void (*usbTxDrainFn)(void);
void usbTxRegisterDrain(usbTxDrainFn fn);

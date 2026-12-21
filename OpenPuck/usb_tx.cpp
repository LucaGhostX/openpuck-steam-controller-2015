#include "port_irq.h"
#include "usb_tx.h"
#include <Adafruit_TinyUSB.h>
#include <Arduino.h>
#include <string.h>
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
#include "pad_trace.h"
#include "config.h"
#endif

// One outbound ring per HID destination. Channels are assigned lazily and
// retained for the session; the USB mode fixes the set of HID objects.
// Device TX runs on core 0; interrupt guards protect same-core access.
#define TX_CHAN_MAX 8
#define TX_RING_N \
	4 // depth per destination; 250 Hz produced, ~1 kHz SOF drain -> stays shallow
#define TX_DATA_MAX \
	64 // CFG_TUD_HID_EP_BUFSIZE -- the largest report any mode sends (63 B + id)

struct TxItem {
	uint8_t rid;
	uint8_t len;
	uint8_t data[TX_DATA_MAX];
};
struct TxChan {
	Adafruit_USBD_HID *hid; // nullptr = free slot
	TxItem ring[TX_RING_N];
	volatile uint8_t head,
		tail; // head=next write, tail=next read; empty when equal
};
static TxChan g_chan[TX_CHAN_MAX];

static inline uint8_t txNext(uint8_t i)
{
	return (uint8_t)((i + 1) % TX_RING_N);
}

void usbTxHid(Adafruit_USBD_HID *hid, uint8_t rid, const void *data,
	      uint16_t len)
{
	if (!hid)
		return;
	if (len > TX_DATA_MAX)
		len = TX_DATA_MAX;
	uint32_t pm = save_and_disable_interrupts();
	// find this destination's channel, or claim a free one
	TxChan *c = nullptr;
	for (int i = 0; i < TX_CHAN_MAX; i++) {
		if (g_chan[i].hid == hid) {
			c = &g_chan[i];
			break;
		}
	}
	if (!c) {
		for (int i = 0; i < TX_CHAN_MAX; i++) {
			if (!g_chan[i].hid) {
				c = &g_chan[i];
				c->hid = hid;
				c->head = c->tail = 0;
				break;
			}
		}
	}
	if (c) {
		uint8_t h = c->head, nx = txNext(h);
		// full -> drop the oldest (advance tail), never the newest
		if (nx == c->tail)
			c->tail = txNext(c->tail);
		c->ring[h].rid = rid;
		c->ring[h].len = (uint8_t)len;
		if (len)
			memcpy(c->ring[h].data, data, len);
		c->head = nx;
	}
	restore_interrupts(pm);
}

// Send at most one ready report per destination per call. A busy endpoint
// is skipped and retried on a subsequent pump without blocking other destinations.
void usbTxDrain(void)
{
	// All device TX runs on core 0, outside host callbacks.
	// Protect the check/set from same-core interrupts without requiring libatomic.
	// Restore interrupts before any TinyUSB call (sendReport may yield).
	static volatile bool draining = false;
	uint32_t pm = save_and_disable_interrupts();
	if (draining) {
		restore_interrupts(pm);
		return;
	}
	draining = true;
	restore_interrupts(pm);
	for (int i = 0; i < TX_CHAN_MAX; i++) {
		TxChan *c = &g_chan[i];
		if (!c->hid)
			continue;
		uint8_t t = c->tail;
		if (t == c->head)
			continue; // empty
		if (!c->hid->ready())
			continue; // endpoint busy / not mounted -> retry on completion/next tick
		TxItem &it = c->ring[t];
		// sendReport copies into the endpoint buffer, so releasing the slot right after is safe.
		if (c->hid->sendReport(it.rid, it.data, it.len)) {
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
   auto &trace=padtrace::ring();
   if(trace.active && trace.mode==MODE_DS4_GAME &&
      it.rid==1 && it.len==63)
    trace.pushEvent({micros(),padtrace::Ds4Submit,it.data[2],
      it.data[3],uint8_t(it.data[6]>>2),it.data[0],it.data[1],
      uint16_t(it.data[9] | (it.data[10]<<8)),0});
#endif
   c->tail = txNext(t);
  }
	}
	pm = save_and_disable_interrupts();
	draining = false;
	restore_interrupts(pm);
}

// Per-slot drain callbacks for non-HID senders (XInput endpoint, WebUSB blob). Registered at setup(), invoked
// from usbTxPump() (loop context). Fixed, tiny capacity; registration is setup-only (single-threaded).
#define TX_DRAIN_MAX 4
static usbTxDrainFn g_drainFns[TX_DRAIN_MAX];
static uint8_t g_nDrain;

void usbTxRegisterDrain(usbTxDrainFn fn)
{
	if (fn && g_nDrain < TX_DRAIN_MAX)
		g_drainFns[g_nDrain++] = fn;
}

// Retain the upstream boost API for compatibility. The RP2040 port does
// not use the upstream nRF52 task-priority mechanism.
void usbTxBoost(void) {}
void usbTxUnboost(void) {}
// Drain from loop context, not from USB completion callbacks.
void usbTxPump(void)
{
	usbTxBoost();
	usbTxDrain();
	for (uint8_t i = 0; i < g_nDrain; i++)
		g_drainFns[i]();
	usbTxUnboost();
}
void usbTxBegin(void)
{
	// Nothing to arm: usbTxPump() is driven directly from loop(). Kept for call-site stability.
}

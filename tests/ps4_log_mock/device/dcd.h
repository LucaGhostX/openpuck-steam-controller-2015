#pragma once
#include <stdint.h>
enum {DCD_EVENT_INVALID,DCD_EVENT_BUS_RESET,DCD_EVENT_UNPLUGGED,DCD_EVENT_SOF,DCD_EVENT_SUSPEND,DCD_EVENT_RESUME,DCD_EVENT_SETUP_RECEIVED,DCD_EVENT_XFER_COMPLETE};
struct dcd_event_t {
 uint8_t event_id;
 struct {uint8_t bmRequestType,bRequest;uint16_t wValue,wIndex,wLength;} setup_received;
 struct {uint8_t ep_addr,result;uint32_t len;} xfer_complete;
};

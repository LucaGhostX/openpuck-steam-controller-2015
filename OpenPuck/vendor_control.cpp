#include "config.h"
#include "xinput_auth.h"
extern bool xboxOgVendorControlXfer(uint8_t, uint8_t, const tusb_control_request_t *);
extern "C" bool __real_tud_vendor_control_xfer_cb(uint8_t, uint8_t, const tusb_control_request_t *);
extern "C" bool __wrap_tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, const tusb_control_request_t *request)
{
 if (g_usbMode == MODE_XBOX) return xinputAuthControl(rhport, stage, request);
 if (g_usbMode == MODE_XBOX_OG && xboxOgVendorControlXfer(rhport, stage, request)) return true;
 return __real_tud_vendor_control_xfer_cb(rhport, stage, request);
}

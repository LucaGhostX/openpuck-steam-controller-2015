#include "usb_mount.h"
uint8_t g_usbMountCount = 1;
int8_t g_usbToBond[NSLOT] = {0, -1, -1, -1};
int8_t g_bondToUsb[NSLOT] = {0, -1, -1, -1};

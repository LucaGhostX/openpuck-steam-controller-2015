#pragma once
#include <stdint.h>
#include "pio_usb.h"
#define ARDUINO_ARCH_RP2040 1
#define USE_TINYUSB 1
#define CFG_TUH_RPI_PIO_USB 1
#define CFG_TUD_ENABLED 1
#define CFG_TUH_ENABLED 1
#define CFG_TUH_HID 5
#define F_CPU 120000000L
#define HID_REPORT_TYPE_FEATURE 3
struct tuh_itf_info_t { struct { uint8_t bInterfaceNumber; } desc; };
struct Adafruit_USBH_Host {
 bool configure_pio_usb(int, pio_usb_configuration_t *cfg) { return cfg->pin_dp == 2; }
 bool begin(int) { return true; }
 void task(int) {}
};
bool tuh_vid_pid_get(uint8_t, uint16_t *, uint16_t *);
bool tuh_hid_itf_get_info(uint8_t, uint8_t, tuh_itf_info_t *);
bool tuh_hid_receive_report(uint8_t, uint8_t);
bool tuh_hid_receive_ready(uint8_t, uint8_t);
bool tuh_hid_set_report(uint8_t, uint8_t, uint8_t, uint8_t, void *, uint16_t);

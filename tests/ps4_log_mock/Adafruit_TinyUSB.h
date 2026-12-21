#pragma once
#include <stdint.h>
#include <cassert>
using hid_report_type_t=uint8_t;
constexpr hid_report_type_t HID_REPORT_TYPE_FEATURE=3;
using GetReport=uint16_t(*)(uint8_t,hid_report_type_t,uint8_t*,uint16_t);
using SetReport=void(*)(uint8_t,hid_report_type_t,const uint8_t*,uint16_t);
extern GetReport getReport;
extern SetReport setReport;
struct MockDevice {
 void setManufacturerDescriptor(const char*){}
 void setProductDescriptor(const char*){}
};
extern MockDevice TinyUSBDevice;
struct Adafruit_USBD_HID {
 void setReportDescriptor(const uint8_t*d,uint16_t n){assert(d && n>0);}
 void setPollInterval(uint8_t n){assert(n==5);}
 void setReportCallback(GetReport g,SetReport s){getReport=g;setReport=s;}
 bool begin(){return true;}
};

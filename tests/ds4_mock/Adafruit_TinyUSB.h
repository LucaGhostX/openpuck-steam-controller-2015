#pragma once
#include <stdint.h>
#include <assert.h>
using hid_report_type_t = uint8_t;
constexpr hid_report_type_t HID_REPORT_TYPE_INPUT = 1;
constexpr hid_report_type_t HID_REPORT_TYPE_OUTPUT = 2;
constexpr hid_report_type_t HID_REPORT_TYPE_FEATURE = 3;
struct tusb_desc_device_t { uint8_t iSerialNumber = 3; };
struct MockDevice {
 tusb_desc_device_t descriptor;
 uint16_t vid=0,pid=0,version=0,deviceVersion=0;
 void setID(uint16_t v,uint16_t p) {vid=v;pid=p;}
 void setVersion(uint16_t v) {version=v;}
 void setDeviceVersion(uint16_t v) {deviceVersion=v;}
 void setManufacturerDescriptor(const char *) {}
 void setProductDescriptor(const char *) {}
 template<typename T> void addInterface(T &) {}
};
extern MockDevice TinyUSBDevice;
inline const uint8_t *tud_descriptor_device_cb() {
 return reinterpret_cast<const uint8_t *>(&TinyUSBDevice.descriptor);
}
using GetReport=uint16_t(*)(uint8_t,hid_report_type_t,uint8_t*,uint16_t);
using SetReport=void(*)(uint8_t,hid_report_type_t,const uint8_t*,uint16_t);
extern GetReport getReport;
extern SetReport setReport;
extern const uint8_t *reportDescriptor;
extern uint16_t reportDescriptorLen;
extern bool outEndpointEnabled;
class Adafruit_USBD_HID {
public:
 void enableOutEndpoint(bool v){outEndpointEnabled=v;}
 void setReportCallback(GetReport g,SetReport s){getReport=g;setReport=s;}
 void setReportDescriptor(const uint8_t *d,uint16_t n){reportDescriptor=d;reportDescriptorLen=n;}
 void setPollInterval(uint8_t v){assert(v==1 || v==5);}
 bool begin(){return true;}
 bool ready(){return true;}
 bool sendReport(uint8_t,const void*,uint16_t);
};

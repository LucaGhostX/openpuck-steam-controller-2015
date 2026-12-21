#pragma once
#include <stdint.h>
#include <assert.h>
#define TUSB_DIR_IN 1
#define TUSB_DIR_OUT 0
using hid_report_type_t = uint8_t;
struct MockDevice {
 uint8_t itf=0, in=1, out=1, attr=0;
 uint16_t vid=0,pid=0,power=0,version=0,deviceVersion=0;
 const char *manufacturer=nullptr,*product=nullptr;
 uint8_t allocInterface(uint8_t n) { uint8_t v=itf; itf+=n; return v; }
 uint8_t allocEndpoint(uint8_t dir) { return dir ? uint8_t(0x80 | in++) : out++; }
 void setID(uint16_t v,uint16_t p) { vid=v;pid=p; }
 void setVersion(uint16_t v) { version=v; }
 void setDeviceVersion(uint16_t v) { deviceVersion=v; }
 void setManufacturerDescriptor(const char *v) { manufacturer=v; }
 void setProductDescriptor(const char *v) { product=v; }
 void setConfigurationAttribute(uint8_t v) { attr=v; }
 bool setConfigurationMaxPower(uint16_t v) { power=v;return true; }
};
extern MockDevice TinyUSBDevice;
extern uint8_t interfaceBytes[32];
extern const uint8_t *reportDescriptor;
extern uint16_t reportDescriptorLen;
extern bool hidReady;
extern void (*outputCallback)(uint8_t,hid_report_type_t,const uint8_t*,uint16_t);
class Adafruit_USBD_HID {
public:
 virtual uint16_t getInterfaceDescriptor(uint8_t,uint8_t*,uint16_t)=0;
 void setReportDescriptor(const uint8_t *d,uint16_t n) { reportDescriptor=d;reportDescriptorLen=n; }
 void enableOutEndpoint(bool v) { assert(v); }
 void setPollInterval(uint8_t v) { assert(v==1); }
 using Get = uint16_t(*)(uint8_t,hid_report_type_t,uint8_t*,uint16_t);
 using Set = void(*)(uint8_t,hid_report_type_t,const uint8_t*,uint16_t);
 void setReportCallback(Get,Set cb) { outputCallback=cb; }
 bool begin() {
  assert(getInterfaceDescriptor(0,nullptr,0)==32);
  assert(TinyUSBDevice.itf==0 && TinyUSBDevice.in==1 && TinyUSBDevice.out==1);
  assert(getInterfaceDescriptor(0,interfaceBytes,31)==0);
  return getInterfaceDescriptor(0,interfaceBytes,32)==32;
 }
 bool ready() { return hidReady; }
};

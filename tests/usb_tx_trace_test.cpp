#include <cassert>
#include <cstdio>
#include "Adafruit_TinyUSB.h"
#include "config.h"
#include "pad_trace.h"
#include "usb_tx.h"

static bool accept=false;
static uint32_t now=0;
uint32_t micros(){return now;}
bool Adafruit_USBD_HID::sendReport(uint8_t,const void*,uint16_t){return accept;}
int main()
{
 Adafruit_USBD_HID hid;
 auto &r=padtrace::ring();
 uint8_t bytes[63]={0};
 bytes[0]=100;bytes[1]=130;bytes[2]=250;bytes[3]=11;
 bytes[6]=37<<2;bytes[9]=0x34;bytes[10]=0x12;
 assert(r.start(MODE_DS4_GAME));
 usbTxHid(&hid,1,bytes,sizeof bytes);
 usbTxDrain();assert(r.eventCount==0);
 accept=true;now=1234;usbTxDrain();assert(r.eventCount==1);
 const auto &e=r.eventAt(0);
 assert(e.kind==padtrace::Ds4Submit&&e.timestampUs==1234&&e.a==250&&
        e.b==11&&e.c==37&&e.x==100&&e.y==130&&e.z==0x1234);
 usbTxDrain();assert(r.eventCount==1);
 usbTxHid(&hid,2,bytes,sizeof bytes);usbTxDrain();assert(r.eventCount==1);
 r.freeze();usbTxHid(&hid,1,bytes,sizeof bytes);usbTxDrain();assert(r.eventCount==1);
 assert(r.start(MODE_XBOX));usbTxHid(&hid,1,bytes,sizeof bytes);usbTxDrain();
 assert(r.eventCount==0);
 puts("PTR2 DS4 accepted report, failed retry, mode/ID and freeze isolation passed");
}

#include "mode_gamecube.h"
#include "bonds.h"
#include "usb_tx.h"
#include <Adafruit_TinyUSB.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
MockDevice TinyUSBDevice;
uint8_t interfaceBytes[32];
const uint8_t *reportDescriptor;
uint16_t reportDescriptorLen;
bool hidReady = true;
void (*outputCallback)(uint8_t,hid_report_type_t,const uint8_t*,uint16_t);
PuckInput g_in[NSLOT] = {};
Slot g_slot[NSLOT] = {};
static uint32_t nowMs;
uint32_t millis() { return nowMs; }
static unsigned count;
static uint8_t wire[GC_PACKET_SIZE];
void usbTxHid(Adafruit_USBD_HID*,uint8_t rid,const void *data,uint16_t len) {
 assert(rid==0x21 && len==36); wire[0]=rid;memcpy(wire+1,data,len); ++count;
}
int main() {
 uint8_t p[GC_PAYLOAD_SIZE];
 PuckInput in{};
 gamecubeBuildReport(in,p);
 const uint8_t neutral[36] = {0x10,0,0,128,128,128,128,0,0};
 assert(!memcmp(p,neutral,36));
 struct Mapping {uint32_t mask; uint8_t index, bit;};
 const Mapping mappings[] = {
  {TB_B,1,1},{TB_A,1,2},{TB_Y,1,4},{TB_X,1,8},
  {TB_DLF,1,16},{TB_DRT,1,32},{TB_DDN,1,64},{TB_DUP,1,128},
  {TB_VIEW,2,1},{TB_MENU,2,1},{TB_LB,2,2},{TB_RB,2,2},{TB_R2,2,4},{TB_L2,2,8}
 };
 for (const auto &m:mappings) {
  in={};in.buttons=m.mask;gamecubeBuildReport(in,p);
  assert(p[m.index]==m.bit && p[3-m.index]==0);
 }
 for (unsigned i=0;i<4;i++) {
  in={}; in.buttons=mappings[i].mask; gamecubeBuildReport(in,p,false);
  assert(p[1]==mappings[i^1].bit && p[2]==0);
 }
 in={};in.buttons=TB_STEAM|TB_L3|TB_R3|TB_L4|TB_R4;
 gamecubeBuildReport(in,p);assert(!memcmp(p,neutral,36));
 in={};in.lx=-32768;in.ly=32767;in.rx=32767;in.ry=-32768;in.lt=79;in.rt=251;
 gamecubeBuildReport(in,p);assert(p[3]==0 && p[4]==255 && p[5]==255 && p[6]==0 && p[7]==79 && p[8]==251 && p[2]==0);
 in.buttons=TB_L2|TB_R2|TB_DDN|TB_DLF;gamecubeBuildReport(in,p);assert(p[1]==0x50 && p[2]==12);
 for (unsigned i=9;i<36;i++) assert(!p[i]);
 g_gamecubeCtl.begin();
 assert(TinyUSBDevice.vid==0x057e && TinyUSBDevice.pid==0x0337 && TinyUSBDevice.version==0x200 && TinyUSBDevice.deviceVersion==0x200);
 assert(TinyUSBDevice.attr==0x80 && TinyUSBDevice.power==500);
 assert(TinyUSBDevice.itf==1 && TinyUSBDevice.in==2 && TinyUSBDevice.out==3);
 const uint8_t expected[32]={9,4,0,0,2,3,0,0,0,9,0x21,0x11,1,0,1,0x22,uint8_t(reportDescriptorLen),uint8_t(reportDescriptorLen>>8),7,5,2,3,37,0,1,7,5,0x81,3,37,0,1};
 assert(!memcmp(interfaceBytes,expected,32));
 // Parse short HID items and count the input/output bits (excluding ID).
 unsigned bits=0,size=0,num=0,outbits=0;uint8_t id=0;
 for(unsigned i=0;i<reportDescriptorLen;) {
  uint8_t tag=reportDescriptor[i++]; unsigned n=tag&3; if(n==3)n=4;
  assert(i+n<=reportDescriptorLen);unsigned val=0;for(unsigned j=0;j<n;j++)val|=unsigned(reportDescriptor[i++])<<(8*j);
  switch(tag&0xfc) {case 0x74:size=val;break;case 0x94:num=val;break;case 0x84:id=val;break;case 0x80:bits+=size*num;break;case 0x90:outbits+=size*num;break;default:break;}
 }
 assert(id==0x21 && bits==288 && outbits==40);
 nowMs=1;g_gamecubeCtl.task();assert(count==1 && !memcmp(wire+1,neutral,36));
 g_gamecubeCtl.task();assert(count==1);
 const uint8_t init=0x13;assert(outputCallback);outputCallback(0,0,&init,1);
 g_slot[0].used=true;g_in[0]=in;nowMs=2;g_gamecubeCtl.task();assert(count==2&&!memcmp(wire+1,p,36));
 hidReady=false;nowMs=3;g_gamecubeCtl.task();assert(count==2);
 hidReady=true;g_slot[0].used=false;g_gamecubeCtl.task();assert(count==3&&!memcmp(wire+1,neutral,36));
 puts("GameCube report, descriptor and mocked stream tests passed");
}

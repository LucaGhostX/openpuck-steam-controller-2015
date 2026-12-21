#include "mode_hidgyro.h"
#include "gamepad_util.h"
#include "triton.h"
#include "config.h"
#include "haptics.h"
#include "usb_mount.h"
#include "usb_tx.h"
#include <Adafruit_TinyUSB.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#ifdef PORT_PS4_LOG
#include "ps4_log.h"
#include "ps4_log_wire.h"
#include <LittleFS.h>
#include <device/dcd.h>
MockFS LittleFS;
uint64_t fake_us=0;
unsigned bootResets=0;
uint8_t _FS_start, _FS_end;
extern "C" void __real_dcd_event_handler(const dcd_event_t *,bool){}
#endif
MockDevice TinyUSBDevice;
GetReport getReport;
SetReport setReport;
const uint8_t *reportDescriptor;
uint16_t reportDescriptorLen;
bool outEndpointEnabled;
uint8_t g_back[4]={16,0,0,0},g_qamMap=0,g_abSwap=0,g_padHaptics=0;
uint8_t g_padStick[2]={PS_OFF,PS_OFF};
PuckInput g_in[NSLOT]{};
unsigned long g_connReplyMs[NSLOT]{};
uint8_t g_usbMountCount=1;
int8_t g_usbToBond[NSLOT]={0,-1,-1,-1};
int8_t g_bondToUsb[NSLOT]={0,-1,-1,-1};
bool hapticLinkUp(int){return false;}
bool haptic82Blocked(int){return true;}
bool relayEnqueue(uint8_t,const uint8_t*,uint8_t,bool,uint8_t,bool){return false;}
static unsigned rumbleCalls=0;
static uint16_t rumbleLeft,rumbleRight;
bool hapticSteamRumble(uint16_t left,uint16_t right,uint8_t slot){
 assert(slot==0);++rumbleCalls;rumbleLeft=left;rumbleRight=right;return true;
}
static uint32_t clockMs=4;
uint32_t millis(){return clockMs;}
uint8_t wire[63]{};
unsigned sends=0;
void usbTxHid(Adafruit_USBD_HID*,uint8_t id,const void *data,uint16_t n){
 assert(id==1 && n==sizeof wire);memcpy(wire,data,n);++sends;
}
static void parseDescriptor(const uint8_t *descriptor,unsigned len,
                            unsigned (&bits)[3][256]){
 unsigned size=0,count=0,id=0;
 for(unsigned i=0;i<len;){
  unsigned tag=descriptor[i++],n=tag&3;if(n==3)n=4;
  assert(i+n<=len);unsigned v=0;
  for(unsigned j=0;j<n;++j)v|=unsigned(descriptor[i++])<<(8*j);
  switch(tag&0xfc){case 0x74:size=v;break;case 0x94:count=v;break;case 0x84:id=v;break;
  case 0x80:bits[0][id]+=size*count;break;case 0x90:bits[1][id]+=size*count;break;case 0xb0:bits[2][id]+=size*count;break;default:break;}
 }
}
int main(){
#ifdef PORT_PS4_LOG
 assert(ps4LogBoot(false)==Ps4LogBoot::Normal);
#endif
 g_hidGyroCtl.usbIdentity();g_hidGyroCtl.beginPool();
 assert(TinyUSBDevice.vid==0x054c && TinyUSBDevice.pid==0x05c4);
 assert(TinyUSBDevice.version==0x0200 && TinyUSBDevice.deviceVersion==0x0120);
 assert(TinyUSBDevice.descriptor.iSerialNumber==3);
 g_hidGyroCtl.setConsoleProfile(true);g_hidGyroCtl.usbIdentity();
 assert(TinyUSBDevice.vid==0x1532 && TinyUSBDevice.pid==0x0401);
 assert(TinyUSBDevice.version==0x0200 && TinyUSBDevice.deviceVersion==0x0100);
 assert(TinyUSBDevice.descriptor.iSerialNumber==0);
 // The next normal boot clears the USB configuration before usbIdentity().
 TinyUSBDevice=MockDevice{};
 g_hidGyroCtl.setConsoleProfile(false);g_hidGyroCtl.usbIdentity();
 assert(TinyUSBDevice.vid==0x054c && TinyUSBDevice.pid==0x05c4);
 assert(TinyUSBDevice.version==0x0200 && TinyUSBDevice.deviceVersion==0x0120);
 assert(TinyUSBDevice.descriptor.iSerialNumber==3);
 assert(getReport && setReport && reportDescriptor);
 // The normal descriptor is exactly the 7F PC descriptor.
 assert(outEndpointEnabled && reportDescriptorLen==162);
 uint32_t hash=2166136261u;
 for(unsigned i=0;i<reportDescriptorLen;++i)
  hash=(hash^reportDescriptor[i])*16777619u;
 assert(hash==0x9d633dd4u);
 unsigned bits[3][256]{};
 parseDescriptor(reportDescriptor,reportDescriptorLen,bits);
 assert(bits[0][1]==63*8 && bits[1][5]==31*8);
 struct Feature{uint8_t id;uint16_t n;};
 const Feature features[]={{2,36},{3,47},{0x12,15},{0x81,6},{0xa3,48}};
 uint8_t b[65];
 for(const auto &f:features){
  assert(bits[2][f.id]==f.n*8);
  memset(b,0xa5,sizeof b);assert(getReport(f.id,HID_REPORT_TYPE_FEATURE,b,f.n)==f.n);
  assert(b[f.n]==0xa5);
  for(unsigned n=0;n<f.n;++n){memset(b,0xa5,sizeof b);assert(getReport(f.id,HID_REPORT_TYPE_FEATURE,b,n)==0);assert(b[n]==0xa5);}
  memset(b,0xa5,sizeof b);assert(getReport(f.id,HID_REPORT_TYPE_FEATURE,b,64)==f.n);assert(b[64]==0xa5);
 }
 assert(getReport(3,HID_REPORT_TYPE_FEATURE,b,47)==47);
 assert(b[0]==0x21 && b[1]==0x27 && b[2]==4 && b[3]==0x42 && b[4]==0);
 auto le=[&](int i){return unsigned(b[i])|(unsigned(b[i+1])<<8);};
 assert(le(9)==1 && le(11)==16 && le(13)==1 && le(15)==8192);
 for(unsigned i=17;i<47;++i)assert(b[i]==0);
 // Verify the exact non-secret version metadata, excluding report ID.
 const uint8_t expectedVersion[48]={
  0x4a,0x75,0x6e,0x20,0x20,0x39,0x20,0x32,0x30,0x31,0x37,0,0,0,0,0,
  0x31,0x32,0x3a,0x33,0x36,0x3a,0x34,0x31,0,0,0,0,0,0,0,0,
  0,1,8,0xb4,1,0,0,0,7,0xa0,0x10,0x20,0,0xa0,2,0};
 assert(getReport(0xa3,HID_REPORT_TYPE_FEATURE,b,48)==48);
 assert(memcmp(b,expectedVersion,48)==0);
 assert(le(34)==0xb408 && le(40)==0xa007);
 // The calibration report stays nominal and the input scales are unchanged.
 assert(getReport(2,HID_REPORT_TYPE_FEATURE,b,36)==36);
 assert(le(6)==16000 && le(8)==49536 && le(18)==1000 && le(20)==1000);
 assert(le(22)==8192 && le(24)==57344);
 uint8_t nominal[36];memcpy(nominal,b,sizeof nominal);
 g_hidGyroCtl.setConsoleProfile(true);
 const uint8_t reference[36]={
  0xfe,0xff,0x0e,0x00,0x04,0x00,0xd4,0x22,
  0x2a,0xdd,0xbb,0x22,0x5e,0xdd,0x81,0x22,
  0x84,0xdd,0x1c,0x02,0x1c,0x02,0x85,0x1f,
  0xb0,0xe0,0xc6,0x20,0xb5,0xe0,0xb1,0x20,
  0x83,0xdf,0x0c,0x00};
 memset(b,0xa5,sizeof b);
 assert(getReport(2,HID_REPORT_TYPE_FEATURE,b,36)==36);
 assert(!memcmp(b,reference,36) && b[36]==0xa5);
 for(unsigned n=0;n<36;++n){memset(b,0xa5,sizeof b);assert(!getReport(2,HID_REPORT_TYPE_FEATURE,b,n));assert(b[n]==0xa5);}
 memset(b,0xa5,sizeof b);
 assert(getReport(2,HID_REPORT_TYPE_FEATURE,b,64)==36);
 assert(!memcmp(b,reference,36) && b[64]==0xa5);
 assert(getReport(0xa3,HID_REPORT_TYPE_FEATURE,b,48)==48);
 assert(!memcmp(b,expectedVersion,48));
 g_hidGyroCtl.setConsoleProfile(false);
 assert(getReport(2,HID_REPORT_TYPE_FEATURE,b,36)==36);
 assert(!memcmp(b,nominal,36));
 assert(!getReport(3,HID_REPORT_TYPE_INPUT,b,47));
 assert(!getReport(3,HID_REPORT_TYPE_FEATURE,nullptr,47));
 // No authentication advertised or supplied by this recognition-only stage.
 for(uint8_t rid:{0xf0,0xf1,0xf2,0xf3}){assert(!bits[2][rid]);assert(!getReport(rid,HID_REPORT_TYPE_FEATURE,b,63));}
 // The configurator must never change DS4 descriptor or callbacks.
 assert(bits[2][0x40]==0 && !getReport(0x40,HID_REPORT_TYPE_FEATURE,b,63));

 g_in[0].buttons=TB_STEAM|TB_A|TB_R4|TB_LPADT;
 g_in[0].lt=42;g_in[0].rt=222;
 g_hidGyroCtl.task();assert(sends==1 && wire[7]==42 && wire[8]==222 && (wire[6]&1));
 assert((wire[6]>>2)==0);
 assert(wire[29]==0x1b);
 g_in[0].batteryPercent=67;
 // Check every sequence value, two wraps and preservation of PS/touch bits.
 for(unsigned i=1;i<=128;++i){
  clockMs+=USB_STREAM_MS;
  g_in[0].buttons=((i&1)?TB_STEAM:0) |
                   ((i&2)?(TB_R4|TB_LPADT|TB_LPADC):0);
  g_hidGyroCtl.task();
  assert(sends==i+1 && (wire[6]>>2)==(i&63));
  assert((wire[6]&3)==(i&3));
  assert(wire[7]==42 && wire[8]==222);
  assert(wire[29]==6);
 }
 // Simulate a fresh prepared capture. Normal profiles keep both endpoints
 // and no authentication declarations; diagnostic profile has a separate
 // descriptor and a read-only cache of the exact streamed input payload.
 g_hidGyroCtl.setConsoleProfile(true);g_hidGyroCtl.beginPool();
 assert(outEndpointEnabled && reportDescriptorLen==485);
 unsigned diagBits[3][256]{};
 parseDescriptor(reportDescriptor,reportDescriptorLen,diagBits);
 assert(diagBits[0][1]==63*8 && diagBits[1][5]==31*8);
 // Console-style descriptor separates the vendor feature collection.
 unsigned depth=0, collections=0;
 for(unsigned i=0;i<reportDescriptorLen;){
  unsigned tag=reportDescriptor[i++],n=tag&3;if(n==3)n=4;
  assert(i+n<=reportDescriptorLen);
  if(tag==0xa1){++depth;++collections;}
  if(tag==0xc0){assert(depth==1);--depth;}
  i+=n;
 }
 assert(depth==0 && collections==2);
 const Feature consoleFeatures[]={
  {0x03,47},{0x02,36},{0x08,3},{0x10,4},{0x11,2},{0x12,15},
  {0x13,22},{0x14,16},{0x15,44},{0x80,6},{0x81,6},{0x82,5},
  {0x83,1},{0x84,4},{0x85,6},{0x86,6},{0x87,35},{0x88,34},
  {0x89,2},{0x90,5},{0x91,3},{0x92,3},{0x93,12},{0xa0,6},
  {0xa1,1},{0xa2,1},{0xa3,48},{0xa4,13},{0xa5,21},{0xa6,21},
  {0xf0,63},{0xf1,63},{0xf2,15},{0xf3,7},{0xa7,1},{0xa8,1},{0xa9,8},
  {0xaa,1},{0xab,57},{0xac,57},{0xad,11},{0xae,1},{0xaf,2},{0xb0,63}
 };
 unsigned expectedBits[256]{};
 for(const auto &f:consoleFeatures)expectedBits[f.id]=f.n*8;
 for(unsigned i=0;i<256;++i){
  assert(diagBits[2][i]==expectedBits[i]);
  if(i!=1)assert(!diagBits[0][i]);
  if(i!=5)assert(!diagBits[1][i]);
 }
 for(const auto &f:consoleFeatures){
  // Only existing implemented reports respond; no invented payloads.
  const bool implemented=f.id==2 || f.id==3 || f.id==0x12 || f.id==0x81 || f.id==0xa3;
  memset(b,0xa5,sizeof b);
  assert(getReport(f.id,HID_REPORT_TYPE_FEATURE,b,f.n)==(implemented?f.n:0));
  assert(b[f.n]==0xa5);
 }
 assert(getReport(2,HID_REPORT_TYPE_FEATURE,b,36)==36);
 assert(!memcmp(b,reference,36));
 assert(getReport(0xa3,HID_REPORT_TYPE_FEATURE,b,48)==48);
 assert(!memcmp(b,expectedVersion,48));
 assert(getReport(3,HID_REPORT_TYPE_FEATURE,b,47)==47);
 assert(b[0]==0x21 && b[1]==0x27 && b[2]==4 && b[3]==0x43 && b[4]==0);
 assert(b[5]==0x2c && b[6]==0x56 && b[17]==0x0d && b[18]==0x0d);
 assert(le(9)==1 && le(11)==16 && le(13)==1 && le(15)==8192);
 // The existing output handler also accepts HID control SET_REPORT.
 const uint8_t output[31]={0,0,0,19,23};
 setReport(5,HID_REPORT_TYPE_OUTPUT,output,sizeof output);
 assert(rumbleCalls==1 && rumbleLeft==23*257 && rumbleRight==19*257);
 setReport(0xf0,HID_REPORT_TYPE_FEATURE,output,sizeof output);
 assert(rumbleCalls==1);
 for(uint8_t rid:{0xf0,0xf1,0xf2,0xf3})
  assert(!getReport(rid,HID_REPORT_TYPE_FEATURE,b,63));
 memset(b,0xa5,sizeof b);
 assert(getReport(1,HID_REPORT_TYPE_INPUT,b,63)==63 && b[63]==0xa5);
 assert(b[0]==128 && b[1]==128 && b[2]==128 && b[3]==128);
 assert(b[4]==8 && b[6]==0 && b[32]==1);
 assert(b[34]==0x80 && b[38]==0x80);
 for(unsigned n=0;n<63;++n){
  memset(b,0xa5,sizeof b);
  assert(!getReport(1,HID_REPORT_TYPE_INPUT,b,n) && b[n]==0xa5);
 }
 assert(!getReport(2,HID_REPORT_TYPE_INPUT,b,63));
 assert(!getReport(1,HID_REPORT_TYPE_INPUT,nullptr,63));
 for(unsigned i=129;i<137;++i){
  clockMs+=USB_STREAM_MS;
  g_in[0].buttons=((i&1)?TB_STEAM:0) |
                   ((i&2)?(TB_R4|TB_LPADT|TB_LPADC):0);
  g_in[0].lpx=int16_t(i*123);g_in[0].lpy=int16_t(-i*101);
  g_in[0].gx=int16_t(i*11);g_in[0].ax=int16_t(i*33);
  g_hidGyroCtl.task();
  assert(sends==i+1 && (wire[6]>>2)==(i&63));
  assert((wire[6]&3)==(i&3));
  for(int read=0;read<3;++read){
   memset(b,0xa5,sizeof b);
   assert(getReport(1,HID_REPORT_TYPE_INPUT,b,64)==63);
   assert(!memcmp(b,wire,63) && b[63]==0xa5 && b[64]==0xa5);
  }
 }
 g_hidGyroCtl.setConsoleProfile(false);g_hidGyroCtl.beginPool();
 assert(outEndpointEnabled && reportDescriptorLen==162);
 hash=2166136261u;
 for(unsigned i=0;i<reportDescriptorLen;++i)
  hash=(hash^reportDescriptor[i])*16777619u;
 assert(hash==0x9d633dd4u);
 assert(!getReport(1,HID_REPORT_TYPE_INPUT,b,63));
 assert(getReport(2,HID_REPORT_TYPE_FEATURE,b,36)==36);
 assert(!memcmp(b,nominal,36));
 for (bool console : {false,true}) {
  g_hidGyroCtl.setConsoleProfile(console);g_hidGyroCtl.beginPool();
  g_psDualTouch=PS_TOUCH_SHARED;g_in[0]={};g_in[0].buttons=TB_R4|TB_LPADT|TB_RPADT|TB_R3|TB_DLF;
  g_in[0].lpx=-32768;g_in[0].rpx=32767;g_in[0].rx=30000;
  clockMs+=USB_STREAM_MS;g_hidGyroCtl.task();
  assert(wire[2]==128&&wire[3]==128&&(wire[4]&15)==8&&!(wire[5]&128)&&!(wire[6]&2));
  assert(!(wire[34]&128)&&!(wire[38]&128)&&wire[34]!=wire[38]);
  g_in[0].buttons|=TB_L4;clockMs+=USB_STREAM_MS;g_hidGyroCtl.task();assert(wire[6]&2);
  g_psDualTouch=PS_TOUCH_SEPARATE;g_in[0].buttons=TB_L4|TB_LPADT|TB_RPADT|TB_R3|TB_DLF;
  clockMs+=USB_STREAM_MS;g_hidGyroCtl.task();assert(wire[2]>128&&(wire[4]&15)==8&&(wire[5]&128)&&!(wire[6]&2));
  g_in[0].buttons=TB_R4|TB_RPADT|TB_R3|TB_DLF;clockMs+=USB_STREAM_MS;g_hidGyroCtl.task();
  assert(wire[2]==128&&(wire[4]&15)==6&&!(wire[5]&128));
  g_psDualTouch=PS_TOUCH_CROSSED;g_in[0].buttons=TB_R4|TB_LPADT|TB_RPADT|TB_R3|TB_DLF;
  clockMs+=USB_STREAM_MS;g_hidGyroCtl.task();assert(wire[2]>128&&(wire[4]&15)==8&&(wire[5]&128)&&!(wire[6]&2));
  g_in[0].buttons=TB_L4|TB_RPADT|TB_R3|TB_DLF;clockMs+=USB_STREAM_MS;g_hidGyroCtl.task();assert(wire[2]==128&&(wire[4]&15)==6&&!(wire[5]&128));
  g_in[0].buttons=TB_DLF;clockMs+=USB_STREAM_MS;g_hidGyroCtl.task();
  assert(wire[2]>128&&(wire[4]&15)==6&&(wire[34]&128)&&(wire[38]&128));
 }
 g_psDualTouch=false;
 puts("DS4 normal/diagnostic descriptor, feature replies, input cache and stream passed");
}

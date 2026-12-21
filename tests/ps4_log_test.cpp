#include "ps4_log.h"
#include "ps4_log_wire.h"
#include "pad_trace.h"
#include "log_save_button.h"
#include "ps4_credentials.h"
#include "pairing_boot.h"
#include "ps4_host_probe.h"
#include <Adafruit_TinyUSB.h>
#include <LittleFS.h>
#include <device/dcd.h>
#include <hardware/sync.h>
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace pslog;
MockFS LittleFS;
MockDevice TinyUSBDevice;
GetReport getReport; SetReport setReport;
static void enterPairing(){assert(ps4LogBoot(true)==Ps4LogBoot::Pairing);ps4LogWebBegin();}
uint64_t fake_us=0;
unsigned bootResets=0;
uint8_t _FS_start, _FS_end;
unsigned passedThrough=0;
extern "C" void __real_dcd_event_handler(const dcd_event_t*,bool){++passedThrough;}
extern "C" void __wrap_dcd_event_handler(const dcd_event_t*,bool);
static uint8_t token=0;
static void cmd(uint8_t op,uint8_t*r,uint8_t slot=0,uint32_t offset=0,uint32_t seq=0,bool prefix=false,const uint8_t *payload=nullptr){
 uint8_t q[packet+1]{};uint8_t *p=q+prefix;
 q[0]=report;p[0]=version;p[1]=++token;p[2]=op;p[3]=slot;write32(p+4,offset);write32(p+8,seq);
 if(payload)std::memcpy(p+12,payload,slot);
 setReport(report,HID_REPORT_TYPE_FEATURE,q,packet+prefix);
 assert(getReport(report,HID_REPORT_TYPE_FEATURE,r,packet)==packet);
 assert(r[0]==version&&r[1]==token&&r[2]==op&&r[3]==Busy);
 ps4LogWebTask();
 assert(getReport(report,HID_REPORT_TYPE_FEATURE,r,packet)==packet);
 assert(r[0]==version&&r[1]==token&&r[2]==op);
}
int main(){
 SaveButton button;
 assert(!button.pressed(false,0));
 assert(!button.pressed(true,10));
 assert(!button.pressed(false,15));
 assert(!button.pressed(true,20));
 assert(!button.pressed(true,49));
 assert(button.pressed(true,50));
 assert(!button.pressed(true,500));
 assert(!button.pressed(false,501));
 assert(!button.pressed(false,531));
 assert(!button.pressed(true,532));
 assert(button.pressed(true,562));
 SaveButton rollover;
 assert(!rollover.pressed(true,UINT32_MAX-10));
 assert(rollover.pressed(true,19));
 volatile uint32_t a=0,b=0;
 assert(!pairing::consume(a,b,false));pairing::arm(a,b);assert(!pairing::consume(a,b,false));
 pairing::arm(a,b);assert(pairing::consume(a,b,true));assert(!pairing::consume(a,b,true));
 pairing::arm(a,b);b=0;assert(!pairing::consume(a,b,true));
 assert(ps4LogBoot(false)==Ps4LogBoot::Normal);enterPairing();uint8_t r[packet]{};
 cmd(Info,r);assert(r[3]==Ok&&!r[4]&&!r[5]&&!r[6]&&!read32(r+8));
 assert(r[57]==1&&r[58]==5&&r[59]==5&&r[60]==7&&r[61]==1);
 const auto beforeHaptic=LittleFS.files;
 cmd(HapticSettings,r,0,6);assert(r[3]==Bad);
 cmd(HapticSettings,r,6,262);assert(r[3]==Bad);
 cmd(HapticSettings,r,6,7,1);assert(r[3]==Bad);
 cmd(HapticSettings,r,5,5);assert(r[3]==Ok&&LittleFS.files==beforeHaptic);
 cmd(HapticSettings,r,6,6);assert(r[3]==Ok);
 enterPairing();cmd(Info,r);assert(r[58]==6&&r[59]==6);
 cmd(PadInfo,r);assert(r[36]==1&&r[37]==1&&ps4LogRightPadMouse());
 cmd(RightPadDefault,r,0);assert(r[3]==Ok&&!ps4LogRightPadMouse());
 enterPairing();cmd(PadInfo,r);assert(r[36]==1&&r[37]==0&&!ps4LogRightPadMouse());
 cmd(RightPadDefault,r,2);assert(r[3]==Bad);
 LittleFS.renameOK=false;cmd(RightPadDefault,r,1);assert(r[3]==Io&&!ps4LogRightPadMouse());
 LittleFS.renameOK=true;cmd(RightPadDefault,r,1);assert(r[3]==Ok);
 enterPairing();assert(ps4LogRightPadMouse());
 LittleFS.files.erase("/right-pad-default");
 cmd(HapticSettings,r,1,7);assert(r[3]==Ok);
 enterPairing();cmd(Info,r);assert(r[58]==1&&r[59]==7);
 LittleFS.renameOK=false;cmd(HapticSettings,r,6,6);assert(r[3]==Io);
 LittleFS.renameOK=true;enterPairing();cmd(Info,r);assert(r[58]==1&&r[59]==7);
 LittleFS.files["/pad-haptics"]={1,0,7};enterPairing();cmd(Info,r);assert(r[58]==5&&r[59]==5);
 // Legacy records migrate in memory, retaining the two explicit pad levels.
 LittleFS.files["/pad-haptics"]={1,6,7};const auto legacyHaptic=LittleFS.files;
 enterPairing();cmd(Info,r);assert(r[58]==6&&r[59]==7&&r[60]==7&&LittleFS.files==legacyHaptic);
 cmd(HapticModeSettings,r,6,7,8);assert(r[3]==Bad);
 cmd(HapticModeSettings,r,6,7,256);assert(r[3]==Bad);
 for(uint8_t mask=0;mask<8;++mask){
  cmd(HapticModeSettings,r,6,7,mask);assert(r[3]==Ok);
  enterPairing();cmd(Info,r);assert(r[58]==6&&r[59]==7&&r[60]==mask);
  assert(ps4LogHapticModes()==mask);
 }
 cmd(HapticModeSettings,r,6,7,0);assert(r[3]==Ok);
 const auto savedModes=LittleFS.files;
 cmd(HapticModeSettings,r,6,7,0);assert(r[3]==Ok&&LittleFS.files==savedModes);
 LittleFS.renameOK=false;cmd(HapticModeSettings,r,5,5,4);assert(r[3]==Io);
 LittleFS.renameOK=true;enterPairing();cmd(Info,r);assert(r[58]==6&&r[59]==7&&r[60]==0);
 cmd(HapticSettings,r,1,7);assert(r[3]==Ok); // old UI cannot reset mask
 enterPairing();cmd(Info,r);assert(r[58]==1&&r[59]==7&&r[60]==0);
 LittleFS.files["/pad-haptics"]={2,5,5,8};enterPairing();cmd(Info,r);assert(r[60]==7);
 LittleFS.files.erase("/pad-haptics");enterPairing();
 // Retired mode cannot be armed or selected; legacy shared settings stay intact.
 assert(!validMode(MODE_PS5_GAME));
 cmd(Arm,r,MODE_PS5_GAME);assert(r[3]==Bad);
 cmd(Settings,r,0,1u<<MODE_PS5_GAME,0);assert(r[3]==Bad);
 LittleFS.files["/web-settings"]={1,uint8_t(legacyModeMask),uint8_t(legacyModeMask>>8),uint8_t(2|(3<<2)|16)};
 enterPairing();cmd(Info,r);assert(read32(r+44)==modeMask&&!r[48]&&r[49]&&r[53]==3&&!r[54]);
 LittleFS.files["/web-settings"]={1,uint8_t(1u<<MODE_PS5_GAME),0,1};
 LittleFS.files["/ps4-auto-on"]={1};
 LittleFS.files["/ps4-arm"]={uint8_t(0x80+MODE_PS5_GAME)};
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::Normal);
 assert(!LittleFS.exists("/ps4-arm"));
 enterPairing();cmd(Info,r);assert(!read32(r+44)&&r[48]);
 LittleFS.files.erase("/ps4-auto-on");
 LittleFS.files.erase("/web-settings");enterPairing();
 // Fresh and legacy filesystems default to off without writes or migration
 // of unrelated settings, even with an all-mode capture mask.
 for (bool legacyOff : {false,true}) {
  LittleFS.files["/web-settings"]={1,uint8_t(modeMask),uint8_t(modeMask>>8),uint8_t(2|(3<<2)|16)};
  if(legacyOff) LittleFS.files["/ps4-auto-off"]={1};
  const auto legacy=LittleFS.files;
  for(uint8_t mode=0;mode<16;++mode)
   if(validMode(mode)) assert(ps4LogBoot(false,mode)==Ps4LogBoot::Normal);
  assert(LittleFS.files==legacy);
  enterPairing();cmd(Info,r);
  assert(!r[6]&&read32(r+44)==modeMask&&!r[48]&&r[49]&&r[53]==3&&!r[54]);
  assert(LittleFS.files==legacy);
  cmd(Auto,r,1);assert(r[3]==Ok&&LittleFS.exists("/ps4-auto-on"));
  assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::AutoCapture);
  enterPairing();cmd(Info,r);assert(r[6]);
  cmd(Auto,r,0);assert(r[3]==Ok&&!LittleFS.exists("/ps4-auto-on"));
  assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::Normal);
  LittleFS.files.clear();
  enterPairing();
 }
 cmd(Info,r);assert(!r[6]);
 cmd(Arm,r,0,0,0,true);assert(r[3]==Ok);enterPairing();cmd(Info,r);assert(r[4]);
 cmd(Cancel,r);assert(r[3]==Ok);cmd(Info,r);assert(!r[4]);
 // The capture and storage path runs four times to exercise replacement.
 for(unsigned run=1;run<=4;++run){
  cmd(Arm,r);assert(r[3]==Ok);assert(ps4LogBoot(false)==Ps4LogBoot::Capture);assert(!getReport(report,HID_REPORT_TYPE_FEATURE,r,packet));assert(LittleFS.exists("/ps4-inflight"));
  ps4LogStart();
  dcd_event_t e{};e.event_id=DCD_EVENT_SETUP_RECEIVED;e.setup_received={0x80,6,0x100,0,18};
  fake_us+=1000;__wrap_dcd_event_handler(&e,true);
  ps4LogEvent(Get,3,3,47,47);
  if(run==4)for(unsigned i=0;i<capacity+10;++i)ps4LogEvent(Set,5,2,31);
  ps4LogTask(true);
  if(run==2){
   ps4LogInputQueued(false);ps4LogInputQueued(true);ps4LogInputQueued(true);
   e.event_id=DCD_EVENT_XFER_COMPLETE;e.xfer_complete={0x81,0,64};
   __wrap_dcd_event_handler(&e,true);__wrap_dcd_event_handler(&e,true);
   e.xfer_complete={0x81,1,0};__wrap_dcd_event_handler(&e,true);
   e.xfer_complete={0x01,0,64};__wrap_dcd_event_handler(&e,true); // OUT ignored
   fake_us+=1000000;ps4LogTask(true);
   fake_us+=1000000;ps4LogTask(true); // zero window reveals polling stopped
   ps4LogInputQueued(false);
   e.xfer_complete={0x81,0,32};__wrap_dcd_event_handler(&e,true); // short IN
   fake_us+=1000000;ps4LogTask(true);
   fake_us+=26999000;ps4LogTask(true);
  } else {fake_us+=30000000;ps4LogTask(true);}
  assert(ps4LogPersist());
  assert(ps4LogBoot(false)==Ps4LogBoot::Normal);enterPairing();cmd(Info,r);assert(r[3]==Ok&&!r[4]&&!r[5]);
 }
 assert(passedThrough==9);
 assert(read32(r+8)==4&&read32(r+20)==2&&read32(r+32)==3);
 // Slot 1 retains the complete run with successful, empty and short-transfer windows.
 {
  File f=LittleFS.open("/ps4-1.bin","r"); Header saved{};
  assert(f.read(reinterpret_cast<uint8_t*>(&saved),sizeof saved)==sizeof saved);
  unsigned windows=0,firsts=0;
  for(unsigned i=0;i<saved.count;++i){Event e{};assert(f.read(reinterpret_cast<uint8_t*>(&e),sizeof e)==sizeof e);
   if(e.kind==Input&&e.a==2)++firsts;
   if(e.kind!=InputWindow)continue;
   if(windows==0)assert(e.x==3&&e.y==2&&e.z==1&&e.w==2);
   if(windows==1)assert(e.x==0&&e.y==0&&e.z==0&&e.w==0);
   if(windows==2)assert(e.x==1&&e.y==0&&e.z==1&&e.w==0);
   ++windows;
  }
  assert(windows==4&&firsts==1); f.close();
 }
 uint32_t size=read32(r+12);assert(size==maxBytes&&read32(r+16)>0);
 Bytes bytes(size);
 for(uint32_t off=0;off<size;){cmd(Read,r,0,off,4);assert(r[3]==Ok&&read32(r+5)==off&&r[4]==std::min<uint32_t>(chunk,size-off));std::memcpy(bytes.data()+off,r+11,r[4]);off+=r[4];}
 Header h{};std::memcpy(&h,bytes.data(),sizeof h);assert(validHeader(h,bytes.size())&&h.sequence==4);
 Event event{};std::memcpy(&event,bytes.data()+32,sizeof event);assert(event.kind==Setup&&event.a==0x80&&event.b==6&&event.x==0x100&&event.z==18);
 cmd(Read,r,0,0,1);assert(r[3]==Bad);cmd(Read,r,0,size,4);assert(r[3]==Bad);cmd(Read,r,3,0,4);assert(r[3]==Bad);
 // Interrupted session remains marked and does not discard older logs.
 cmd(Arm,r);assert(ps4LogBoot(false)==Ps4LogBoot::Capture);assert(ps4LogBoot(false)==Ps4LogBoot::Normal);enterPairing();cmd(Info,r);assert(r[5]&&read32(r+8)==4);
 cmd(Erase,r);assert(r[3]==Ok);cmd(Info,r);assert(!read32(r+8)&&!read32(r+20)&&!read32(r+32));
 // Pending USB IRQs at capture boundaries must not precede Start or follow End.
 for(unsigned reason=0;reason<3;++reason){
  cmd(Arm,r);assert(r[3]==Ok);
  assert(ps4LogBoot(false)==Ps4LogBoot::Capture);
  auto inject=[](){
   dcd_event_t e{};e.event_id=DCD_EVENT_SETUP_RECEIVED;
   e.setup_received={0x80,6,0x100,0,18};
   __wrap_dcd_event_handler(&e,true);
  };
  mockPendingIrq=inject;ps4LogStart();assert(!mockPendingIrq);
  if(reason==2)for(unsigned i=0;i<capacity+10;++i)ps4LogEvent(Set);
  fake_us+=1000;
  mockPendingIrq=inject;ps4LogFinish(reason!=0,reason==2);
  assert(!mockPendingIrq&&!mockIrqDisabled);
  ps4LogFinish(true);ps4LogEvent(Get);assert(ps4LogPersist());
  File f=LittleFS.open("/ps4-0.bin","r");Header saved{};
  assert(f.read(reinterpret_cast<uint8_t*>(&saved),sizeof saved)==sizeof saved);
  unsigned starts=0,ends=0,setups=0;
  for(unsigned i=0;i<saved.count;++i){
   Event e{};assert(f.read(reinterpret_cast<uint8_t*>(&e),sizeof e)==sizeof e);
   if(e.kind==Start){++starts;assert(i==0);}
   if(e.kind==End){++ends;assert(i+1==saved.count&&e.a==reason);}
   if(e.kind==Setup)++setups;
  }
  assert(starts==1&&ends==1&&setups==1);
  if(reason==2)assert(saved.count==capacity&&saved.dropped>0);
  f.close();enterPairing();cmd(Erase,r);assert(r[3]==Ok);
 }
 // Automatic capture is opt-in and persistent across boots.
 cmd(Info,r);assert(!r[6]&&r[7]);
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::Normal);
 enterPairing();cmd(Auto,r,1);assert(r[3]==Ok);
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::AutoCapture);
 ps4LogStart();fake_us+=30000000;ps4LogTask(true);assert(ps4LogPersist());
 enterPairing();cmd(Info,r);assert(read32(r+8)==1&&!r[5]);
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::AutoCapture);
 ps4LogStart();fake_us+=1000000;ps4LogTask(true);
 enterPairing();cmd(Info,r);assert(r[5]&&read32(r+8)==1);
 cmd(Auto,r,2);assert(r[3]==Bad);
 cmd(Auto,r,0);assert(r[3]==Ok);enterPairing();cmd(Info,r);assert(!r[6]);
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::Normal);
 enterPairing();cmd(Arm,r);assert(ps4LogBoot(false,MODE_XBOX)==Ps4LogBoot::Capture);
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::Normal);
 enterPairing();cmd(Auto,r,1);assert(r[3]==Ok);cmd(Info,r);assert(r[6]);
 // Pairing doesn't consume a one-shot capture or create a new log.
 cmd(Arm,r);enterPairing();cmd(Info,r);assert(r[4]&&read32(r+8)==1);
 cmd(Cancel,r);assert(r[3]==Ok);
 // Unacknowledged BOOTSEL requests expire without rebooting.
 {
  uint8_t q[packet]{};q[0]=version;q[1]=++token;q[2]=Bootsel;
  setReport(report,HID_REPORT_TYPE_FEATURE,q,packet);
  ps4LogWebTask();fake_us+=8000000;ps4LogWebTask();
  assert(bootResets==0);
  assert(getReport(report,HID_REPORT_TYPE_FEATURE,r,packet)==packet&&r[3]==Bad);
 }
 // BOOTSEL is deferred until the success response has been read.
 cmd(Bootsel,r);assert(r[3]==Ok&&bootResets==0);
 fake_us+=299000;ps4LogWebTask();assert(bootResets==0);
 fake_us+=1000;ps4LogWebTask();assert(bootResets==1);
 enterPairing();cmd(Info,r);assert(read32(r+8)==1&&r[6]);
 LittleFS.mountOK=false;assert(ps4LogBoot(false)==Ps4LogBoot::Normal);enterPairing();cmd(Info,r);assert(r[3]==Io);
 // Replay the observed PS4 enumeration with logging inactive. A successful
 // final A3 data+status transfer is required before requesting a reboot.
 struct Setup { uint8_t t,r; uint16_t v,i,n; };
 const Setup ps4[]={
  {0,5,6,0,0},{0x80,6,0x100,0,8},{0x80,6,0x100,0,18},
  {0x80,6,0x300,0,2},{0x80,6,0x300,0,4},{0x80,6,0x303,0x409,2},
  {0x80,6,0x303,0x409,34},{0x80,6,0x301,0x409,2},{0x80,6,0x301,0x409,56},
  {0x80,6,0x302,0x409,2},{0x80,6,0x302,0x409,40},
  {0x80,6,0x200,0,9},{0x80,6,0x200,0,41},{0,9,1,0,0},
  {0x81,6,0x2200,0,162},{0x21,0x0a,0,0,0},
  {0xa1,1,0x302,0,37},{0xa1,1,0x3a3,0,49}};
 auto setup=[&](Setup r){dcd_event_t e{};e.event_id=DCD_EVENT_SETUP_RECEIVED;
  e.setup_received={r.t,r.r,r.v,r.i,r.n};__wrap_dcd_event_handler(&e,true);};
 auto bus=[&](uint8_t id){dcd_event_t e{};e.event_id=id;__wrap_dcd_event_handler(&e,true);};
 auto completion=[&](uint8_t ep,uint8_t result,uint32_t len){dcd_event_t e{};
  e.event_id=DCD_EVENT_XFER_COMPLETE;e.xfer_complete={ep,result,len};__wrap_dcd_event_handler(&e,true);};
 auto replay=[&](){for(auto r:ps4)setup(r);};
 ps4HostProbeBegin(true);bus(DCD_EVENT_BUS_RESET);replay();
 assert(!ps4HostProbeMatched());completion(0x80,0,49);assert(!ps4HostProbeMatched());
 completion(0,0,0);assert(ps4HostProbeMatched());
 bus(DCD_EVENT_BUS_RESET);assert(!ps4HostProbeMatched());
 replay();completion(0x80,0,49);bus(DCD_EVENT_UNPLUGGED);completion(0,0,0);assert(!ps4HostProbeMatched());
 ps4HostProbeBegin(true);replay();completion(0x80,1,0);completion(0,0,0);assert(!ps4HostProbeMatched());
 ps4HostProbeBegin(true);replay();setup({0x80,6,0x100,0,18});completion(0x80,0,49);completion(0,0,0);assert(!ps4HostProbeMatched());
 ps4HostProbeBegin(false);replay();completion(0x80,0,49);completion(0,0,0);assert(!ps4HostProbeMatched());
 // Windows trace: reset, full device descriptor, config read of 255 bytes;
 // later GET 12/02 reads of 64 bytes rather than the PS4 sequence.
 ps4HostProbeBegin(true);setup({0x80,6,0x100,0,64});bus(DCD_EVENT_BUS_RESET);
 setup({0,5,32,0,0});setup({0x80,6,0x100,0,18});setup({0x80,6,0x200,0,255});
 setup({0xa1,1,0x312,0,64});setup({0xa1,1,0x302,0,64});completion(0,0,0);
 assert(!ps4HostProbeMatched());
 // Generic host with otherwise similar enumeration but an extra feature
 // read (Linux/mobile behavior is not presumed from the Windows trace).
 ps4HostProbeBegin(true);for(unsigned i=0;i<sizeof(ps4)/sizeof(ps4[0])-2;++i)setup(ps4[i]);
 setup({0xa1,1,0x312,0,16});setup(ps4[16]);setup(ps4[17]);completion(0x80,0,49);completion(0,0,0);
 assert(!ps4HostProbeMatched());
 // Handoff is volatile, checked only on watchdog reset, consumed once.
 ps4host::arm(a,b,false);assert(!ps4host::isConsole(a,b,false));assert(ps4host::isConsole(a,b,true));
 assert(!pairing::consume(a,b,true));assert(!ps4host::isConsole(a,b,true));
 ps4host::arm(a,b,true);assert(a==ps4host::consoleManual&&ps4host::isConsole(a,b,true));
 b=0;assert(!ps4host::isConsole(a,b,true));
 // A manual trace survives the internal reboot even when auto logging is off
 // and the saved controller mode was not DS4.
 LittleFS.mountOK=true;enterPairing();cmd(Auto,r,0);cmd(Arm,r);
 assert(ps4LogBoot(false,MODE_XBOX)==Ps4LogBoot::Capture);ps4LogStart();
 assert(ps4LogBoot(false,MODE_XBOX,true)==Ps4LogBoot::Capture);ps4LogStart();
 fake_us+=30000000;ps4LogTask(true);assert(ps4LogPersist());assert(ps4LogBoot(false,MODE_XBOX,true)==Ps4LogBoot::Normal);
 // New settings persist without changing the saved controller mode.
 enterPairing();cmd(Info,r);assert(r[7]==255&&r[54]&&read32(r+44)==(1u<<MODE_DS4_GAME)&&r[48]==1&&!r[49]);
 cmd(Settings,r,0,modeMask,2);assert(r[3]==Ok);
 enterPairing();cmd(Info,r);assert(read32(r+44)==modeMask&&!r[48]&&r[49]);
 assert(!ps4LogSwitchSwap());cmd(Settings,r,0,1,1);assert(r[3]==Bad);
 cmd(Settings,r,0,modeMask,4);assert(r[3]==Bad);
 LittleFS.renameOK=false;cmd(Settings,r,0,1u<<MODE_DS4_GAME,1);assert(r[3]==Io);LittleFS.renameOK=true;
 enterPairing();cmd(Info,r);assert(read32(r+44)==modeMask&&!r[48]&&r[49]);
 cmd(Info,r);assert(!r[53]&&!ps4LogDualTouch());
 cmd(DualTouch,r,1);assert(r[3]==Ok);enterPairing();cmd(Info,r);
 assert(r[53]&&ps4LogDualTouch()&&read32(r+44)==modeMask&&!r[48]&&r[49]);
 cmd(Settings,r,0,modeMask,2);assert(r[3]==Ok);enterPairing();cmd(Info,r);assert(r[53]);
 cmd(DualTouch,r,2);assert(r[3]==Ok);enterPairing();cmd(Info,r);assert(r[53]==2 && ps4LogDualTouch()==2);
 cmd(Settings,r,0,modeMask,2);assert(r[3]==Ok);enterPairing();cmd(Info,r);assert(r[53]==2);
 cmd(DualTouch,r,3);assert(r[3]==Ok);enterPairing();cmd(Info,r);assert(r[53]==3 && ps4LogDualTouch()==3);
 cmd(Settings,r,0,modeMask,2);assert(r[3]==Ok);enterPairing();cmd(Info,r);assert(r[53]==3&&!r[48]&&r[49]);
 cmd(DualTouch,r,4);assert(r[3]==Bad);
 cmd(DualTouch,r,0);assert(r[3]==Ok);enterPairing();cmd(Info,r);assert(!r[53]);
 // Atomic save of all controller settings; legacy log commands preserve GC.
 cmd(ControllerSettings,r,3,1);assert(r[3]==Ok);enterPairing();cmd(Info,r);
 assert(r[48]&&!r[54]&&r[53]==3&&r[49]&&read32(r+44)==modeMask&&!ps4LogGameCubeSwap());
 cmd(Settings,r,0,modeMask,2);assert(r[3]==Ok);enterPairing();cmd(Info,r);assert(!r[54]&&r[53]==3);
 LittleFS.renameOK=false;cmd(ControllerSettings,r,0,3);assert(r[3]==Io);LittleFS.renameOK=true;
 enterPairing();cmd(Info,r);assert(!r[54]&&r[53]==3);
 cmd(ControllerSettings,r,4,3);assert(r[3]==Bad);cmd(ControllerSettings,r,0,4);assert(r[3]==Bad);
 cmd(ControllerSettings,r,0,2);assert(r[3]==Ok);enterPairing();cmd(Info,r);assert(r[54]&&!r[48]&&!r[53]&&r[49]);
 // Preview wire encoding includes both contacts, axes, triggers and motion.
 PuckInput in{};in.buttons=TB_A|TB_LPADT|TB_RPADT;in.lx=-32768;in.ly=32767;in.rpx=-1234;in.rpy=2345;in.gx=-42;in.lt=123;in.rt=255;
 ps4LogWebInput(in,true,true);cmd(Preview,r);assert(r[3]==Ok&&r[4]&&read32(r+5)==in.buttons&&r[40]==LinkReceiving);
 auto axis=[&](unsigned i){return int16_t(uint16_t(r[9+2*i]) | uint16_t(r[10+2*i])<<8);};
 assert(axis(0)==-32768&&axis(1)==32767&&axis(6)==-1234&&axis(7)==2345&&axis(11)==-42&&r[37]==123&&r[38]==255);
 assert(r[39]==0); // unavailable, compatible with legacy reserved byte
 for(unsigned pct=0;pct<=100;++pct){
  in.batteryPercent=uint8_t(pct);
  ps4LogWebInput(in,true,true);cmd(Preview,r);
  assert(r[39]==pct+1 && axis(6)==-1234 && r[37]==123 && r[38]==255);
 }
 in.batteryPercent=101;ps4LogWebInput(in,true,true);cmd(Preview,r);assert(!r[39]);
 in.batteryPercent=70;
 ps4LogWebInput(in,true,false);cmd(Preview,r);assert(r[4]&&r[39]==71&&r[40]==LinkIdle);
 ps4LogWebInput(in,false,false);cmd(Preview,r);assert(!r[4]&&!read32(r+5)&&!axis(0)&&!r[37]&&!r[39]&&r[40]==LinkWaiting);
 // A selected scope alone cannot enable automatic capture.
 assert(ps4LogBoot(false,MODE_SW_PRO)==Ps4LogBoot::Normal);
 enterPairing();cmd(Auto,r,1);assert(r[3]==Ok);
 assert(ps4LogBoot(false,MODE_SW_PRO)==Ps4LogBoot::AutoCapture&&ps4LogCaptureMode()==MODE_SW_PRO);
 ps4LogStart();
 const auto beforeLong=LittleFS.files;
 SteamHostStats hs{};hs.initialized=true;hs.interfaces=4;
 for(unsigned i=0;i<60;++i){
  completion(0x81,0,20);fake_us+=15000000;
  // Simulate recurring control traffic in addition to the summaries.
  if(i%2==0){
   ps4LogEvent(pslog::Setup,0xa1,1,0x3f3,0,8);ps4LogEvent(Get,0xf3,3,7,0);
   ps4LogEvent(Control,0x80,0,1);ps4LogEvent(Control,0,0,0);
  }
  hs.reports+=1250;hs.rawReports+=1252;hs.lastTaskMs=uint32_t(fake_us/1000)-1;
  hs.maxTaskGapMs=6721;hs.maxReportGapMs=50;
  if(i==0){hs.mounts=4;hs.connects=1;hs.unlockRequests=2;hs.unlocks=1;}
  if(i==1){hs.timeouts=1;hs.disconnects=1;hs.failures=2;hs.unmounts=1;}
  ps4LogHostSample(hs,i==0);ps4LogTask(true);
  assert(LittleFS.files==beforeLong);
 }
 assert(ps4LogPersist());
 enterPairing();cmd(Info,r);assert(!r[5]);
 uint32_t newest=0;unsigned newestSlot=0;for(unsigned i=0;i<3;++i)if(read32(r+8+i*12)>newest){newest=read32(r+8+i*12);newestSlot=i;}
 assert(newest);cmd(Read,r,newestSlot,0,newest);assert(r[3]==Ok);Event start{};memcpy(&start,r+11+sizeof(Header),sizeof start);assert(start.kind==Start&&start.a==MODE_SW_PRO&&start.x==900);
 const char *names[]={"/ps4-0.bin","/ps4-1.bin","/ps4-2.bin"};File longLog=LittleFS.open(names[newestSlot],"r");Header lh{};longLog.read(reinterpret_cast<uint8_t*>(&lh),sizeof lh);assert(lh.count<capacity&&!lh.dropped);
 unsigned generic=0,hostWindows=0,coreWindows=0,commands=0;
 for(unsigned i=0;i<lh.count;++i){Event e{};longLog.read(reinterpret_cast<uint8_t*>(&e),sizeof e);
  if(e.kind==GenericWindow){assert(e.y==1&&e.z==0);++generic;}
  if(e.kind==HostWindow){assert(e.x==1250&&e.a==4);if(hostWindows==1)assert(e.y==1&&e.w==1);++hostWindows;}
  if(e.kind==HostTiming){assert(e.x==6721&&e.y==50);++coreWindows;}
  if(e.kind==HostCommandTiming){assert(e.w==1252);if(commands==0)assert(e.y==2&&e.z==1);++commands;}
 }
 assert(generic==60&&hostWindows==60&&coreWindows==60&&commands==60);longLog.close();
 // Selective logging and one-shot force are independent of normal mode.
 cmd(Settings,r,0,1u<<MODE_GAMECUBE,1);assert(r[3]==Ok);
 assert(ps4LogBoot(false,MODE_SW_PRO)==Ps4LogBoot::Normal);
 assert(ps4LogBoot(false,MODE_GAMECUBE)==Ps4LogBoot::AutoCapture);
 enterPairing();cmd(Auto,r,0);cmd(Arm,r,99);assert(r[3]==Bad);
 cmd(Arm,r,MODE_SW_PRO);assert(r[3]==Ok);assert(ps4LogBoot(false,MODE_XBOX)==Ps4LogBoot::Capture&&ps4LogCaptureMode()==MODE_SW_PRO);
 assert(ps4LogBoot(false,MODE_XBOX)==Ps4LogBoot::Normal);
 enterPairing();cmd(Arm,r,0x80);assert(r[3]==Ok);assert(ps4LogBoot(false,MODE_PS3)==Ps4LogBoot::Capture&&ps4LogCaptureMode()==MODE_PS3);
 assert(ps4LogBoot(false,MODE_PS3)==Ps4LogBoot::Normal);
 // Synthetic container only: not a real key or signature.
 enterPairing();cmd(Info,r);assert((r[7]&4)&&!r[52]);
 Bytes cred(ps4cred::prefix+ps4cred::minKey+4,0);
 write32(cred.data(),ps4cred::magic);write32(cred.data()+4,ps4cred::minKey);
 cred[ps4cred::prefix]=0x30;cred[ps4cred::prefix+1]=0x82;
 cred[ps4cred::prefix+2]=1;cred[ps4cred::prefix+3]=252;
 write32(cred.data()+cred.size()-4,ps4cred::crc32(cred.data(),cred.size()-4));
 assert(ps4cred::valid(cred.data(),cred.size()));
 auto upload=[&](const Bytes &b){cmd(AuthBegin,r,0,b.size());assert(r[3]==Ok);
  for(size_t off=0;off<b.size();){const auto n=std::min(ps4cred::chunk,b.size()-off);
   cmd(AuthChunk,r,n,off,0,false,b.data()+off);off+=n;assert(r[3]==Ok&&read32(r+4)==off);}
 };
 cmd(AuthBegin,r,0,1);assert(r[3]==Bad);
 upload(cred);cmd(AuthCommit,r);assert(r[3]==Ok&&LittleFS.files.at("/ps4-credentials")==cred);
 cmd(DualTouch,r,1);assert(r[3]==Ok);enterPairing();cmd(Info,r);assert(r[52]&&r[53]&&LittleFS.files.at("/ps4-credentials")==cred);
 cmd(DualTouch,r,0);assert(r[3]==Ok);
 enterPairing();cmd(Info,r);assert(r[52]);
 auto corrupt=cred;corrupt[30]^=1;upload(corrupt);cmd(AuthCommit,r);assert(r[3]==Bad&&LittleFS.files.at("/ps4-credentials")==cred);
 LittleFS.renameOK=false;upload(cred);cmd(AuthCommit,r);assert(r[3]==Io);LittleFS.renameOK=true;
 assert(LittleFS.files.at("/ps4-credentials")==cred&&!LittleFS.exists("/ps4-credentials-tmp"));
 cmd(AuthBegin,r,0,cred.size());cmd(AuthChunk,r,1,1,0,false,cred.data());assert(r[3]==Bad);
 cmd(AuthBegin,r,0,cred.size());cmd(AuthChunk,r,1,0,0,false,cred.data());assert(r[3]==Ok);
 fake_us+=30000000;ps4LogWebTask();cmd(AuthChunk,r,1,1,0,false,cred.data());assert(r[3]==Bad);
 upload(cred);cmd(AuthCancel,r);cmd(AuthCommit,r);assert(r[3]==Bad);
 cmd(AuthErase,r);assert(r[3]==Ok&&!LittleFS.exists("/ps4-credentials"));
 enterPairing();cmd(Info,r);assert(!r[52]);
 // No filesystem writes during active or frozen captures; explicit save only.
 cmd(Erase,r);assert(r[3]==Ok);
 cmd(Settings,r,0,1u<<MODE_DS4_GAME,3);assert(r[3]==Ok);
 cmd(Auto,r,1);assert(r[3]==Ok);
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::AutoCapture);
 ps4LogStart();const auto initial=LittleFS.files;
 assert(!ps4LogPersist());
 for(unsigned i=0;i<5;++i){fake_us+=10000000;ps4LogTask(true);assert(LittleFS.files==initial);}
 ps4LogFinish(true);assert(LittleFS.files==initial);
 LittleFS.renameOK=false;assert(!ps4LogPersist());assert(LittleFS.files==initial);
 LittleFS.renameOK=true;assert(ps4LogPersist());assert(!ps4LogPersist());
 const auto first=LittleFS.files.at(names[0]);
 assert(first[first.size()-12]==End&&first[first.size()-11]==1);
 enterPairing();cmd(Info,r);assert(!r[5]&&r[55]==2&&(r[56]&0x80)&&(r[56]&1)&&read32(r+8)==1);
 // Re-enter pairing before a manual save: preserve previous log, no new slot.
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::AutoCapture);
 ps4LogStart();fake_us+=1000000;ps4LogTask(true);
 enterPairing();cmd(Info,r);assert(r[5]&&read32(r+8)==1&&!read32(r+20));
 // Expiry freezes the capture without writing. Manual save remains available.
 cmd(Settings,r,0,1u<<MODE_DS4_GAME,1);assert(r[3]==Ok);
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::AutoCapture);
 ps4LogStart();const auto shortInitial=LittleFS.files;
 fake_us+=30000000;ps4LogTask(true);
 fake_us+=10000000;ps4LogTask(true);assert(LittleFS.files==shortInitial);
 ps4LogFinish(true,true);assert(ps4LogPersist());
 enterPairing();cmd(Info,r);assert(!r[5]&&r[55]==2&&r[56]==0x83);
 assert(read32(r+8)==1&&read32(r+20)==2&&!read32(r+32));
 assert(LittleFS.files.at(names[0])==first);
 // One-shot capture saved via the pairing chord uses the same RAM path.
 cmd(Arm,r,MODE_DS4_GAME);assert(r[3]==Ok);
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::Capture);
 ps4LogStart();const auto beforeChord=LittleFS.files;
 fake_us+=1000000;ps4LogTask(true);
 ps4LogFinish(true,true);assert(LittleFS.files==beforeChord);
 LittleFS.renameOK=false;assert(!ps4LogPersist()&&LittleFS.files==beforeChord);
 LittleFS.renameOK=true;assert(ps4LogPersist()&&!ps4LogPersist());
 enterPairing();cmd(Info,r);assert(!r[4]&&!r[5]&&r[56]==0x87);
 const auto chordLog=LittleFS.files.at(names[2]);
 assert(chordLog[chordLog.size()-12]==End&&chordLog[chordLog.size()-11]==2);
 // The independent trace is manual, one-shot, and never modifies
 // existing USB log slots, settings or automatic-capture opt-in.
 cmd(Info,r);assert(r[62]==1);
 const auto existing=LittleFS.files;
 cmd(PadInfo,r);assert(r[3]==Ok&&!r[4]&&!r[5]&&!r[6]);
 cmd(PadArm,r,1);assert(r[3]==Bad);
 cmd(PadArm,r);assert(r[3]==Ok);
 cmd(Arm,r);assert(r[3]==Bad);
 cmd(PadInfo,r);assert(r[4]);
 enterPairing();cmd(PadInfo,r);assert(r[4]); // no consumption in pairing
 cmd(PadCancel,r);assert(r[3]==Ok&&LittleFS.files==existing);
 cmd(Arm,r);assert(r[3]==Ok);cmd(PadArm,r);assert(r[3]==Bad);
 cmd(Cancel,r);assert(r[3]==Ok);
 cmd(PadArm,r);assert(r[3]==Ok);
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::PadCapture);
 auto &trace=padtrace::ring();
 assert(trace.active&&!trace.frozen&&trace.mode==MODE_DS4_GAME);
 const auto during=LittleFS.files;
 for(unsigned i=0;i<padtrace::capacity+11;++i)
  trace.push({8000,uint16_t(i),padtrace::Touch,int16_t(i),-20,400,0,50,0});
 for(unsigned i=0;i<padtrace::eventCapacity+3;++i)
  trace.pushEvent({i,padtrace::Ds4Submit,128,127,0,128,128,0,0});
 assert(trace.eventCount==padtrace::eventCapacity&&trace.eventOverwritten==3);
 assert(trace.eventAt(0).timestampUs==3);
 assert(trace.count==padtrace::capacity&&trace.overwritten==11);
 assert(trace.at(0).sequence==11&&trace.at(trace.count-1).sequence==padtrace::capacity+10);
 assert(LittleFS.files==during&&!ps4LogPadPersist());
 trace.freeze();trace.push({});assert(trace.count==padtrace::capacity);
 assert(LittleFS.files==during);
 LittleFS.renameOK=false;assert(!ps4LogPadPersist()&&trace.frozen&&LittleFS.files==during);
 LittleFS.renameOK=true;assert(ps4LogPadPersist()&&!trace.active&&!trace.frozen);
 assert(!ps4LogPadPersist());
 enterPairing();cmd(PadInfo,r);
 assert(r[3]==Ok&&!r[4]&&!r[5]&&r[6]&&r[7]&&read32(r+8)==padtrace::maxBytes&&
        read32(r+12)==padtrace::capacity&&read32(r+16)==11&&read32(r+20)==MODE_DS4_GAME);
 cmd(PadArm,r);assert(r[3]==Bad); // never overwrite a saved capture
 Bytes traceBytes(padtrace::maxBytes);
 for(uint32_t off=0;off<traceBytes.size();){
  cmd(PadRead,r,0,off,traceBytes.size());
  assert(r[3]==Ok&&read32(r+5)==off&&r[4]==std::min<uint32_t>(chunk,traceBytes.size()-off));
  std::memcpy(traceBytes.data()+off,r+11,r[4]);off+=r[4];
 }
 padtrace::Header ph{};std::memcpy(&ph,traceBytes.data(),sizeof ph);
 padtrace::EventHeader eh{};std::memcpy(&eh,traceBytes.data()+16,sizeof eh);
 assert(padtrace::validHeader(ph,traceBytes.size(),eh)&&ph.count==padtrace::capacity);
 assert(eh.count==padtrace::eventCapacity&&eh.overwritten==3);
 padtrace::Event ev{};std::memcpy(&ev,traceBytes.data()+24+
   ph.count*sizeof(padtrace::Sample),sizeof ev);
 assert(ev.timestampUs==3&&ev.kind==padtrace::Ds4Submit&&ev.a==128);
 padtrace::Sample sample{};std::memcpy(&sample,traceBytes.data()+24,sizeof sample);
 assert(sample.sequence==11&&sample.rawX==11&&sample.rawY==-20&&sample.velocityX==50);
 cmd(PadRead,r,0,traceBytes.size(),traceBytes.size());assert(r[3]==Bad);
 cmd(PadRead,r,0,0,traceBytes.size()-1);assert(r[3]==Bad);
 for(const auto &item:existing) assert(LittleFS.files.at(item.first)==item.second);
 cmd(PadErase,r);assert(r[3]==Ok&&!LittleFS.exists("/pad-trace.bin"));
 // Failed marker consumption frees the diagnostic allocation and leaves
 // the arm request intact for retry, without touching unrelated files.
 cmd(PadArm,r);assert(r[3]==Ok);
 LittleFS.renameOK=false;
 assert(ps4LogBoot(false,MODE_XBOX)==Ps4LogBoot::Normal);
 assert(!trace.active&&!trace.samples&&LittleFS.exists("/pad-trace-arm"));
 LittleFS.renameOK=true;
 enterPairing();cmd(PadCancel,r);assert(r[3]==Ok&&LittleFS.files==existing);
 // Power loss/reboot without saving must not restart this trace.
 cmd(PadArm,r);assert(r[3]==Ok);
 assert(ps4LogBoot(false,MODE_XBOX)==Ps4LogBoot::PadCapture);
 assert(ps4LogBoot(false,MODE_XBOX)==Ps4LogBoot::Normal);
 enterPairing();cmd(PadInfo,r);assert(!r[4]&&r[5]&&!r[6]);
 cmd(PadErase,r);assert(r[3]==Ok&&LittleFS.files==existing);
 // Legacy saved captures are still exportable after firmware upgrade.
 Bytes legacy(36,0);padtrace::Header legacyHeader{padtrace::legacyMagic,1,0,MODE_DS4_GAME};
 std::memcpy(legacy.data(),&legacyHeader,sizeof legacyHeader);
 LittleFS.files["/pad-trace.bin"]=legacy;
 cmd(PadInfo,r);assert(r[3]==Ok&&r[7]&&read32(r+8)==36&&
    read32(r+24)==padtrace::legacyMagic&&read32(r+28)==0);
 cmd(PadRead,r,0,0,36);assert(r[3]==Ok&&r[4]==36);
 cmd(PadErase,r);assert(r[3]==Ok&&LittleFS.files==existing);
 // Corrupt traces can still be explicitly deleted without affecting other logs.
 LittleFS.files["/pad-trace.bin"]={1,2,3};
 cmd(PadInfo,r);assert(r[3]==Ok&&r[6]&&!r[7]);
 cmd(PadErase,r);assert(r[3]==Ok&&LittleFS.files==existing);
 puts("PTR1/PTR2: one-shot, ring order, one save, retry, read chunks, interruption and isolation passed");
 puts("USB diagnostic save: GP14 debounce, pairing-shortcut reason, RAM-only windows, manual/expired save and retry passed");
 puts("PS4 credential storage: synthetic container, CRC, offsets, timeout, rollback, persistence and logical deletion passed");
 puts("Advanced WebHID: mode masks, one-shot targets, layout persistence, preview, 15-minute generic log passed");
 puts("PS4 host probe: exact PS4 sequence, final control completion, nonmatches, reset, watchdog handoff and resumed manual capture passed");
 puts("PS4 log: manual/auto capture, retention, chunking, interrupted capture and deferred BOOTSEL passed (mock FS/USB)");
}

#include "ps4_log.h"
#include "ps4_log_wire.h"
#include "pad_trace.h"
#include <Adafruit_TinyUSB.h>
#include <LittleFS.h>
#include <device/dcd.h>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
using namespace pslog;
MockFS LittleFS;
MockDevice TinyUSBDevice;
GetReport getReport; SetReport setReport;
uint64_t fake_us=0;
unsigned bootResets=0;
uint8_t _FS_start, _FS_end;
extern "C" void __real_dcd_event_handler(const dcd_event_t*,bool){}
extern "C" void __wrap_dcd_event_handler(const dcd_event_t*,bool);
// Count only explicit nothrow array allocations by the capture buffers.
struct Allocation { void *p; size_t bytes; };
static Allocation active[4]{};
static unsigned attempts, failAt;
static size_t liveBytes;
void* operator new[](size_t n) {
 if(auto p=std::malloc(n)) return p;
 throw std::bad_alloc();
}
void* operator new[](size_t n,const std::nothrow_t&) noexcept {
 if(++attempts==failAt) return nullptr;
 void *p=std::malloc(n);
 if(p) {
  for(auto &a:active) if(!a.p) {a={p,n};liveBytes+=n;return p;}
  std::abort();
 }
 return nullptr;
}
void operator delete[](void *p) noexcept {
 if(p) {
  for(auto &a:active) if(a.p==p){liveBytes-=a.bytes;a={};break;}
  std::free(p);
 }
}
void operator delete[](void *p,size_t) noexcept {::operator delete[](p);}
void operator delete[](void *p,const std::nothrow_t&) noexcept {::operator delete[](p);}
static uint8_t token;
static uint8_t cmd(uint8_t op,uint8_t *r,uint8_t slot=0,uint32_t offset=0,uint32_t seq=0){
 uint8_t q[packet]{};q[0]=version;q[1]=++token;q[2]=op;q[3]=slot;
 write32(q+4,offset);write32(q+8,seq);
 setReport(report,HID_REPORT_TYPE_FEATURE,q,packet);
 ps4LogWebTask();
 assert(getReport(report,HID_REPORT_TYPE_FEATURE,r,packet)==packet);
 assert(r[0]==version&&r[1]==token&&r[2]==op);
 return r[3];
}
static void testHostProbe(){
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
}
static void pairing(){
 assert(ps4LogBoot(true)==Ps4LogBoot::Pairing);
 ps4LogWebBegin();
}
int main(){
 uint8_t r[packet]{};
 assert(ps4LogBoot(false)==Ps4LogBoot::Normal);
 testHostProbe();
 pairing(); assert(!liveBytes&&!attempts);
#ifdef PORT_NO_DIAGNOSTICS
 for(auto path:{"/ps4-arm","/ps4-inflight","/ps4-auto-on","/ps4-0.bin",
                "/pad-trace-arm","/pad-trace-inflight","/pad-trace.bin"})
  LittleFS.files[path]={1,2,3};
 const auto old=LittleFS.files;
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::Normal);
 assert(ps4LogBoot(false,MODE_DS4_GAME,true)==Ps4LogBoot::Normal);
 pairing();
 assert(cmd(Info,r)==Ok&&!r[4]&&!r[5]&&!r[6]&&r[7]==255&&
        r[55]==captureUnavailable&&r[62]==1&&!read32(r+8));
 assert(cmd(PadInfo,r)==Ok&&!r[4]&&!r[5]&&!r[6]&&!r[7]&&r[36]==1&&!r[38]);
 for(uint8_t op:{Read,Arm,Erase,Cancel,Auto,Settings,PadArm,PadCancel,PadRead,PadErase})
  assert(cmd(op,r)==Unsupported);
 assert(LittleFS.files==old);
 assert(cmd(RightPadDefault,r,0)==Ok&&!ps4LogRightPadMouse());
 assert(cmd(ControllerSettings,r,PS_TOUCH_CROSSED,0)==Ok&&!ps4LogSwitchSwap()&&!ps4LogGameCubeSwap());
 assert(cmd(HapticModeSettings,r,5,6,3)==Ok&&ps4LogHapticModes()==3);
 pairing();assert(cmd(PadInfo,r)==Ok&&r[36]==1&&r[37]==0);
 assert(cmd(Info,r)==Ok&&r[58]==5&&r[59]==6&&r[60]==3&&r[53]==PS_TOUCH_CROSSED);
 PuckInput input{};input.batteryPercent=80;ps4LogWebInput(input,true,true);
 assert(cmd(Preview,r)==Ok&&r[4]&&r[39]==81&&r[40]==LinkReceiving);
 ps4LogWebInput(input,true,false);assert(cmd(Preview,r)==Ok&&r[4]&&r[40]==LinkIdle);
 assert(cmd(Bootsel,r)==Ok);
 for(const auto &[path,bytes]:old) assert(LittleFS.files.at(path)==bytes);
 assert(!liveBytes&&!attempts);
 std::puts("Standard: no capture allocations, existing logs unchanged, unsupported commands, live preview and settings passed");
#else
 constexpr size_t usbBytes=capacity*sizeof(Event);
 constexpr size_t padBytes=padtrace::capacity*sizeof(padtrace::Sample)+padtrace::eventCapacity*sizeof(padtrace::Event);
 static_assert(usbBytes==8192&&padBytes==39424);
 // 64 KiB with 7 free blocks: USB fits, full PTR2 does not.
 LittleFS.stats.usedBytes=9*4096;
 assert(cmd(PadInfo,r)==Ok&&r[38]==1&&r[39]==3);
 assert(cmd(PadArm,r)==NoSpace&&!LittleFS.exists("/pad-trace-arm"));
 assert(cmd(Arm,r)==Ok);
 // Space may change between arming and normal boot.
 LittleFS.stats.usedBytes=12*4096;
 assert(ps4LogBoot(false)==Ps4LogBoot::Normal&&!attempts);
 assert(LittleFS.exists("/ps4-arm")&&!LittleFS.exists("/ps4-inflight"));
 pairing();
 assert(cmd(PadInfo,r)==Ok&&r[39]==1);
 assert(cmd(Cancel,r)==Ok);
 assert(cmd(Arm,r)==NoSpace&&cmd(Auto,r,1)==NoSpace);
 LittleFS.stats.usedBytes=0;
 assert(cmd(Auto,r,1)==Ok);
 LittleFS.stats.usedBytes=12*4096;
 assert(ps4LogBoot(false)==Ps4LogBoot::Normal&&!attempts);
 pairing();assert(cmd(Auto,r,0)==Ok);
 LittleFS.infoOK=false;
 assert(cmd(PadInfo,r)==Ok&&r[39]==0);
 assert(cmd(Arm,r)==Io&&cmd(PadArm,r)==Io);
 LittleFS.infoOK=true;LittleFS.stats.usedBytes=0;
 assert(cmd(PadInfo,r)==Ok&&r[39]==7);
 assert(cmd(Arm,r)==Ok&&!attempts&&!liveBytes);
 failAt=1;assert(ps4LogBoot(false)==Ps4LogBoot::Normal&&!liveBytes);
 assert(LittleFS.exists("/ps4-arm")&&!LittleFS.exists("/ps4-inflight"));
 failAt=0;assert(ps4LogBoot(false)==Ps4LogBoot::Capture&&liveBytes==usbBytes);
 ps4LogStart();fake_us+=30000000;ps4LogTask(true);
 assert(liveBytes==usbBytes);
 LittleFS.renameOK=false;assert(!ps4LogPersist()&&liveBytes==usbBytes);
 LittleFS.renameOK=true;assert(ps4LogPersist()&&!liveBytes);
 ps4LogEvent(Get);assert(!liveBytes);
 pairing();assert(cmd(Auto,r,1)==Ok);
 failAt=attempts+1;assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::Normal&&!liveBytes);
 assert(!LittleFS.exists("/ps4-inflight"));
 failAt=0;assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::AutoCapture&&liveBytes==usbBytes);
 pairing();assert(!liveBytes);
 assert(cmd(PadArm,r)==Ok);
 failAt=attempts+2;
 assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::Normal&&!liveBytes);
 assert(LittleFS.exists("/pad-trace-arm")&&!LittleFS.exists("/pad-trace-inflight"));
 failAt=0;assert(ps4LogBoot(false,MODE_DS4_GAME)==Ps4LogBoot::PadCapture&&liveBytes==padBytes);
 padtrace::ring().freeze();
 LittleFS.renameOK=false;assert(!ps4LogPadPersist()&&liveBytes==padBytes);
 LittleFS.renameOK=true;assert(ps4LogPadPersist()&&!liveBytes);
 pairing();assert(!liveBytes);
 std::puts("Debug: zero idle payload, on-demand USB/PTR2 allocation, OOM, frozen capture and retry/release passed");
#endif
}

#include "ps4_log.h"
#ifdef PORT_PS4_LOG
#include "ps4_log_wire.h"
#include "pad_trace.h"
#include "pad_haptics.h"
#include "ps4_host_probe.h"
#include "ps4_credentials.h"
#include "ps4_auth.h"
#include <Arduino.h>
#include <Adafruit_TinyUSB.h>
#include <LittleFS.h>
#include <device/dcd.h>
#include <hardware/sync.h>
#include <pico/time.h>
#include <pico/bootrom.h>
#include <string.h>
#include <new>
using namespace pslog;
#ifndef PORT_NO_DIAGNOSTICS
static const char *const paths[] = {"/ps4-0.bin", "/ps4-1.bin", "/ps4-2.bin"};
static constexpr char armPath[] = "/ps4-arm";
static constexpr char inflightPath[] = "/ps4-inflight";
static constexpr char padArmPath[]="/pad-trace-arm";
static constexpr char padInflightPath[]="/pad-trace-inflight";
static constexpr char padPath[]="/pad-trace.bin";
static constexpr char padTemp[]="/pad-trace-tmp";
// Only an explicit opt-in enables automatic capture, including after
// upgrading firmware that used an implicit default-on policy.
static constexpr char autoOnPath[] = "/ps4-auto-on";
#endif
static constexpr char settingsPath[] = "/web-settings";
static constexpr char settingsTemp[] = "/web-settings-tmp";
static constexpr char hapticPath[] = "/pad-haptics";
static constexpr char hapticTemp[] = "/pad-haptics-tmp";
static uint8_t padSetting[2] = {pad_haptics::defaultSetting, pad_haptics::defaultSetting};
static uint8_t hapticModes = pad_haptics::allModes;
uint8_t ps4LogHapticSetting(unsigned pad) { return padSetting[pad & 1]; }
uint8_t ps4LogHapticModes() { return hapticModes; }
static uint16_t autoMask=1u<<MODE_DS4_GAME;
static bool switchSwap=true, gameCubeSwap=true, longCapture=false;
static bool rightPadMouse=true;
bool ps4LogRightPadMouse() { return rightPadMouse; }
static uint8_t dualTouch=PS_TOUCH_SINGLE;
static uint8_t capturePersonality=MODE_DS4_GAME;
static PuckInput webInput{};
static bool webConnected, webReceiving;
uint8_t ps4LogCaptureMode() { return capturePersonality; }
bool ps4LogSwitchSwap() { return switchSwap; }
bool ps4LogGameCubeSwap() { return gameCubeSwap; }
uint8_t ps4LogDualTouch() { return dualTouch; }
void ps4LogWebInput(const PuckInput &input, bool connected, bool receiving) {
 webInput=connected ? input : PuckInput{}; webConnected=connected;
 webReceiving=connected && receiving;
}
#ifndef PORT_NO_DIAGNOSTICS
static constexpr char tempPath[] = "/ps4-tmp";
static Event *events=nullptr;
static uint32_t count, dropped, started;
static bool frozen;
static SteamHostStats hostNow{}, hostPrevious{};
static bool hostConnected, hostSampled;
static uint32_t coreLast, coreGapMs;
static volatile bool capturing, inputComplete;
// One bounded summary per second, rather than one event per USB packet.
static uint16_t queued, completed, failed, psQueued;
static uint32_t lastWindow;
static void increment(uint16_t &n) { if (n != UINT16_MAX) ++n; }
void ps4LogInputQueued(bool psPressed) {
 uint32_t irq=save_and_disable_interrupts();
 if (capturing) { increment(queued); if (psPressed) increment(psQueued); }
 restore_interrupts(irq);
}
static uint16_t capped(uint32_t v) { return v>UINT16_MAX?UINT16_MAX:uint16_t(v); }
void ps4LogHostSample(const SteamHostStats &stats, bool connected) {
 if (!capturing) return;
 hostNow=stats; hostConnected=connected; hostSampled=true;
}
static void flushInputWindow(uint32_t now) {
 uint32_t irq=save_and_disable_interrupts();
 const uint16_t q=queued, c=completed, f=failed, p=psQueued;
 queued=completed=failed=psQueued=0;
 restore_interrupts(irq);
 const uint16_t elapsed=capped(now-lastWindow);
 lastWindow=now;
 // a/b carry elapsed milliseconds as LE16; x/y/z/w carry four counts.
 ps4LogEvent(capturePersonality==MODE_DS4_GAME?InputWindow:GenericWindow,
              uint8_t(elapsed),uint8_t(elapsed>>8),q,c,f,p);
 if (hostSampled) {
  ps4LogEvent(HostWindow,hostNow.interfaces,
      uint8_t(hostNow.initialized|(hostConnected<<1)),
      capped(hostNow.reports-hostPrevious.reports),
      capped(hostNow.timeouts-hostPrevious.timeouts),
      capped(hostNow.connects-hostPrevious.connects),
      capped(hostNow.disconnects-hostPrevious.disconnects));
  const uint16_t gap=capped(coreGapMs);
  ps4LogEvent(HostTiming,uint8_t(gap),uint8_t(gap>>8),
      capped(hostNow.maxTaskGapMs),capped(hostNow.maxReportGapMs),
      capped(hostNow.mounts-hostPrevious.mounts),
      capped(hostNow.unmounts-hostPrevious.unmounts));
  const uint16_t age=hostNow.initialized?capped(now-hostNow.lastTaskMs):0;
  ps4LogEvent(HostCommandTiming,uint8_t(age),uint8_t(age>>8),
      capped(hostNow.failures-hostPrevious.failures),
      capped(hostNow.unlockRequests-hostPrevious.unlockRequests),
      capped(hostNow.unlocks-hostPrevious.unlocks),
      capped(hostNow.rawReports-hostPrevious.rawReports));
  hostPrevious=hostNow;
 }
 coreGapMs=0;
}
static bool mountedLast;
static void releaseEvents() {
 uint32_t irq=save_and_disable_interrupts();
 capturing=false; frozen=false;
 Event *old=events; events=nullptr;
 restore_interrupts(irq);
 delete[] old;
}
// All allocation takes place before USB is attached and the crypto worker starts.
static bool reserveEvents() {
 events=new(std::nothrow) Event[capacity];
 return events!=nullptr;
}
#endif
static bool fsReady;
#ifndef PORT_NO_DIAGNOSTICS
// Budget the temporary file while the previous capture is still present.
// Allow for CTZ links and two blocks of metadata copy-on-write.
static uint8_t captureSpace() {
 FSInfo info{};
 if (!fsReady || !LittleFS.info(info) || info.blockSize<=64 ||
     info.usedBytes>info.totalBytes) return 0;
 const uint64_t block=info.blockSize;
 const uint64_t freeBlocks=(info.totalBytes-info.usedBytes)/block;
 const auto fits=[&](uint64_t bytes) {
  return freeBlocks>=2+(bytes+block-65)/(block-64);
 };
 return 1 | (fits(pslog::maxBytes)?2:0) | (fits(padtrace::maxBytes)?4:0);
}
static Status captureSpaceStatus(uint8_t kind) {
 const uint8_t space=captureSpace();
 return !(space&1)?Io:(space&kind)?Ok:NoSpace;
}
#endif

static constexpr char authPath[]="/ps4-credentials";
static constexpr char authTemp[]="/ps4-credentials-tmp";
static uint8_t authData[ps4cred::maxSize];
static size_t authExpected, authReceived;
static uint32_t authLast;
static bool authStored;
static void clearAuthUpload() {
 ps4cred::wipe(authData,sizeof authData);
 authExpected=authReceived=0;
}
static bool loadAuthStatus() {
 File f=LittleFS.open(authPath,"r");
 const size_t n=f?f.size():0;
 const bool ok=f && ps4cred::validSize(n) &&
               f.read(authData,n)==n && ps4cred::valid(authData,n);
 if(f) f.close();
 clearAuthUpload();
 return ok;
}
size_t ps4LogReadCredentials(uint8_t *out,size_t capacity) {
 if(!fsReady||!out) return 0;
 File f=LittleFS.open(authPath,"r"); const size_t n=f?f.size():0;
 const bool ok=f&&n<=capacity&&ps4cred::validSize(n)&&f.read(out,n)==n&&ps4cred::valid(out,n);
 if(f) f.close();
 if(!ok) ps4cred::wipe(out,capacity);
 return ok?n:0;
}
static bool saveAuth() {
 File f=LittleFS.open(authTemp,"w");
 bool ok=f && f.write(authData,authExpected)==authExpected;
 if(f) f.close();
 if(ok) {
  File verify=LittleFS.open(authTemp,"r");
  ok=verify && verify.size()==authExpected;
  uint8_t block[64];
  for(size_t off=0;ok && off<authExpected;) {
   size_t n=authExpected-off;
   if(n>sizeof block) n=sizeof block;
   ok=verify.read(block,n)==n && !memcmp(block,authData+off,n);
   off+=n;
  }
  ps4cred::wipe(block,sizeof block);
  if(verify) verify.close();
 }
 if(ok) ok=LittleFS.rename(authTemp,authPath);
 if(!ok) LittleFS.remove(authTemp);
 return ok;
}
static Adafruit_USBD_HID webHid;
static bool webEnabled;
static const uint8_t descriptor[] = {
 0x06,0x60,0xff, 0x09,0x61, 0xa1,0x01,
 0x85,report, 0x09,0x62, 0x15,0x00,0x26,0xff,0x00,
 0x75,0x08,0x95,packet,0xb1,0x02,
 0x09,0x63,0x81,0x02,0xc0
};
static uint8_t request[packet], response[packet];
static volatile bool pending, processing;
static volatile bool bootRequested;
static volatile bool bootAcked;
static volatile uint32_t bootAckMs;
static uint32_t bootRequestMs;

#ifndef PORT_NO_DIAGNOSTICS
void ps4LogEvent(uint8_t kind, uint8_t a, uint8_t b, uint16_t x,
                 uint16_t y, uint16_t z, uint16_t w) {
 uint32_t irq=save_and_disable_interrupts();
 if (capturing) {
  if (count<capacity-(kind==End?0u:1u)) events[count++]={uint32_t(time_us_64()/1000)-started,kind,a,b,0,x,y,z,w};
  else ++dropped;
 }
 restore_interrupts(irq);
}
#endif
static ps4host::Probe hostProbe;
static volatile bool hostProbeEnabled;
static volatile bool hostProbeConfirmed;
static bool hostProbeDataOk;
void ps4HostProbeBegin(bool enabled) {
 uint32_t irq=save_and_disable_interrupts();
 hostProbe.reset(); hostProbeEnabled=enabled; hostProbeConfirmed=false; hostProbeDataOk=false;
 restore_interrupts(irq);
}
bool ps4HostProbeMatched() {
 uint32_t irq=save_and_disable_interrupts();
 const bool matched=hostProbeEnabled && hostProbeConfirmed;
 restore_interrupts(irq);
 return matched;
}
extern "C" void __real_dcd_event_handler(const dcd_event_t *, bool);
#ifndef PORT_NO_DIAGNOSTICS
static bool authControl;
#endif
extern "C" void __wrap_dcd_event_handler(const dcd_event_t *e, bool isr) {
 if (e->event_id==DCD_EVENT_SETUP_RECEIVED) {
  const auto &r=e->setup_received;
  if (hostProbeEnabled && !hostProbeConfirmed) {
   if (hostProbe.matched()) hostProbe.reject(); // interrupted final control read
   hostProbe.setup(r.bmRequestType,r.bRequest,r.wValue,r.wIndex,r.wLength);
  }
#ifndef PORT_NO_DIAGNOSTICS
  authControl=ps4AuthEnabled() && (r.bmRequestType==0xa1||r.bmRequestType==0x21) &&
      (r.bRequest==1||r.bRequest==9) && r.wValue>=0x03f0 && r.wValue<=0x03f3;
  if(!authControl) ps4LogEvent(Setup,r.bmRequestType,r.bRequest,r.wValue,r.wIndex,r.wLength);
#endif
 } else if (e->event_id==DCD_EVENT_BUS_RESET || e->event_id==DCD_EVENT_UNPLUGGED ||
            e->event_id==DCD_EVENT_SUSPEND || e->event_id==DCD_EVENT_RESUME) {
  if (hostProbeEnabled && (e->event_id==DCD_EVENT_BUS_RESET ||
                           e->event_id==DCD_EVENT_UNPLUGGED)) {
   hostProbe.reset(); hostProbeConfirmed=false; hostProbeDataOk=false;
  }
#ifndef PORT_NO_DIAGNOSTICS
  authControl=false;
  ps4LogEvent(Bus,e->event_id);
#endif
 } else if (e->event_id==DCD_EVENT_XFER_COMPLETE && (e->xfer_complete.ep_addr & 0x0f)==0) {
  // Wait for the final feature read's successful control status stage.
  if (hostProbeEnabled && hostProbe.matched() && !hostProbeConfirmed) {
   const auto &x=e->xfer_complete;
   if (x.result!=0) hostProbe.reject();
   else if (x.ep_addr==0x80 && x.len==49) hostProbeDataOk=true;
   else if (x.ep_addr==0 && x.len==0 && hostProbeDataOk) hostProbeConfirmed=true;
   else hostProbe.reject();
  }
#ifndef PORT_NO_DIAGNOSTICS
  if(!authControl || e->xfer_complete.result!=0) ps4LogEvent(Control,e->xfer_complete.ep_addr,e->xfer_complete.result,
              uint16_t(e->xfer_complete.len));
 } else if (e->event_id==DCD_EVENT_XFER_COMPLETE &&
            (e->xfer_complete.ep_addr & 0x80)) {
  uint32_t irq=save_and_disable_interrupts();
  if (capturing) {
   const bool ok=e->xfer_complete.result==0 && (capturePersonality==MODE_DS4_GAME ?
                 e->xfer_complete.len==64 : e->xfer_complete.len>0);
   if(ok) increment(completed); else increment(failed);
   if (!inputComplete && e->xfer_complete.len>0) {
    inputComplete=true;
    ps4LogEvent(Input,2,e->xfer_complete.result,uint16_t(e->xfer_complete.len));
   }
  }
  restore_interrupts(irq);
#endif
 }
 __real_dcd_event_handler(e,isr);
}
#ifndef PORT_NO_DIAGNOSTICS
static bool loadHeader(unsigned slot, Header &h, bool *finished=nullptr) {
 if(finished) *finished=false;
 h={};
 if (!fsReady || slot>=3) return false;
 File f=LittleFS.open(paths[slot],"r");
 if (!f) return false;
 bool ok=f.read(reinterpret_cast<uint8_t*>(&h),sizeof h)==sizeof h && validHeader(h,f.size());
 if(ok && finished && h.count) {
  Event last{};
  *finished=f.seek(sizeof h+(h.count-1)*sizeof(Event)) &&
      f.read(reinterpret_cast<uint8_t*>(&last),sizeof last)==sizeof last && last.kind==End;
 }
 f.close();
 if (!ok) h={};
 return ok;
}
static bool saveLog() {
 Header h{};
 uint32_t seq[3]{};
 for(unsigned i=0;i<3;++i) if(loadHeader(i,h)) seq[i]=h.sequence;
 const uint32_t next=nextSequence(seq);
 if(!next) return false;
 const unsigned slot=targetSlot(seq);
 // The capture is frozen and the USB session is ending.
 uint32_t irq=save_and_disable_interrupts();
 h={magic,next,count,dropped};
 restore_interrupts(irq);
 File f=LittleFS.open(tempPath,"w");
 if (!f) return false;
 size_t n=h.count*sizeof(Event);
 bool ok=f.write(reinterpret_cast<const uint8_t*>(&h),sizeof h)==sizeof h &&
         f.write(reinterpret_cast<const uint8_t*>(events),n)==n;
 f.close();
 // LittleFS rename atomically replaces an existing regular file.
 if (ok) {
  File verify=LittleFS.open(tempPath,"r");
  ok=verify && verify.size()==sizeof h+n;
  if(verify) verify.close();
 }
 if (ok) ok=LittleFS.rename(tempPath,paths[slot]);
 if (!ok) LittleFS.remove(tempPath);
 return ok;
}
static bool loadPadHeader(padtrace::Header &h,padtrace::EventHeader &e) {
 h={}; e={};
 if(!fsReady) return false;
 File f=LittleFS.open(padPath,"r");
 if(!f) return false;
 bool ok=f.read(reinterpret_cast<uint8_t*>(&h),sizeof h)==sizeof h;
 if(ok && h.magic==padtrace::magic)
  ok=f.read(reinterpret_cast<uint8_t*>(&e),sizeof e)==sizeof e;
 ok=ok && padtrace::validHeader(h,f.size(),e) &&
    h.mode<16 && (legacyModeMask & (1u<<h.mode));
 f.close();
 if(!ok) { h={}; e={}; }
 return ok;
}
bool ps4LogPadPersist() {
 auto &trace=padtrace::ring();
 if(!trace.frozen || !fsReady || LittleFS.exists(padPath)) return false;
 const auto h=trace.header();
 const auto e=trace.eventHeader();
 File f=LittleFS.open(padTemp,"w");
 if(!f) return false;
 bool ok=f.write(reinterpret_cast<const uint8_t*>(&h),sizeof h)==sizeof h &&
    f.write(reinterpret_cast<const uint8_t*>(&e),sizeof e)==sizeof e;
 for(unsigned i=0;ok && i<h.count;++i)
  ok=f.write(reinterpret_cast<const uint8_t*>(&trace.at(i)),
             sizeof(padtrace::Sample))==sizeof(padtrace::Sample);
 for(unsigned i=0;ok && i<e.count;++i)
  ok=f.write(reinterpret_cast<const uint8_t*>(&trace.eventAt(i)),
             sizeof(padtrace::Event))==sizeof(padtrace::Event);
 f.close();
 if(ok) {
  File verify=LittleFS.open(padTemp,"r");
  ok=verify && verify.size()==padtrace::wireSize(h,e);
  if(verify) verify.close();
 }
 if(ok) ok=LittleFS.rename(padTemp,padPath);
 if(!ok) { LittleFS.remove(padTemp); return false; }
 trace.reset();
 LittleFS.remove(padInflightPath);
 return true;
}
#endif
// The Arduino-Pico linker exports the filesystem bounds for the selected FQBN.
extern uint8_t _FS_start, _FS_end;
static bool mountLogFS() {
 LittleFSConfig cfg;
 cfg.setAutoFormat(false);
 LittleFS.setConfig(cfg);
 if (LittleFS.begin()) return true;
 const uintptr_t start=reinterpret_cast<uintptr_t>(&_FS_start);
 const uintptr_t end=reinterpret_cast<uintptr_t>(&_FS_end);
 // Only initialize an erased dedicated partition, never format a damaged log store.
 if (end<=start || end-start!=65536) return false;
 for (uintptr_t p=start;p<end;++p)
  if (*reinterpret_cast<const uint8_t*>(p)!=0xff) return false;
 return LittleFS.format() && LittleFS.begin();
}
#ifndef PORT_NO_DIAGNOSTICS
static bool makeMarker(const char *path, uint8_t marker=1) {
 if (LittleFS.exists(path)) return true;
 File f=LittleFS.open(path,"w");
 bool ok=f && f.write(&marker,1)==1;
 if(f) f.close();
 if(!ok || !LittleFS.exists(path)) { LittleFS.remove(path); return false; }
 return true;
}
#endif
// Four bytes, versioned and validated. Legacy automatic toggle is migrated
// on read; no EEPROM changes and no overwrite of a damaged settings file.
static void loadSettings() {
 autoMask=1u<<MODE_DS4_GAME; switchSwap=true; gameCubeSwap=true; longCapture=false; dualTouch=PS_TOUCH_SINGLE;
 if (!fsReady) return;
 File f=LittleFS.open(settingsPath,"r"); uint8_t v[4]{};
 if (f && f.size()==sizeof v && f.read(v,sizeof v)==sizeof v && v[0]==1 &&
     !(v[3]&~31u) && ((v[3]>>2)&3u)<=PS_TOUCH_CROSSED) {
  const uint16_t m=uint16_t(v[1]) | uint16_t(v[2])<<8;
  if (!(m & ~legacyModeMask)) {
   autoMask=m & modeMask;
   switchSwap=v[3]&1; longCapture=v[3]&2; dualTouch=(v[3]>>2)&3u; gameCubeSwap=!(v[3]&16);
  }
 }
 if (f) f.close();
}
static bool saveSettings(uint16_t m, bool swap, bool longer, uint8_t dual, bool gcSwap) {
 const uint8_t v[]={1,uint8_t(m),uint8_t(m>>8),uint8_t(swap|(longer<<1)|(dual<<2)|(!gcSwap<<4))};
 File f=LittleFS.open(settingsTemp,"w");
 bool ok=f && f.write(v,sizeof v)==sizeof v;
 if(f) f.close();
 if(ok) ok=LittleFS.rename(settingsTemp,settingsPath);
 if(!ok) { LittleFS.remove(settingsTemp); return false; }
 autoMask=m; switchSwap=swap; longCapture=longer; dualTouch=dual; gameCubeSwap=gcSwap; return true;
}
// Separate record keeps older configurators and the existing settings intact.
static void loadHaptics() {
 padSetting[0]=padSetting[1]=pad_haptics::defaultSetting;
 hapticModes=pad_haptics::allModes;
 if (!fsReady) return;
 File f=LittleFS.open(hapticPath,"r"); uint8_t v[4]{};
 const size_t n=f ? f.size() : 0;
 if ((n==3 || n==4) && f.read(v,n)==n &&
     ((n==3 && v[0]==1) || (n==4 && v[0]==2 && v[3]<=pad_haptics::allModes)) &&
     pad_haptics::validSetting(v[1]) && pad_haptics::validSetting(v[2])) {
  padSetting[0]=v[1]; padSetting[1]=v[2];
  if(n==4) hapticModes=v[3];
 }
 if(f) f.close();
}
static bool saveHaptics(uint8_t left,uint8_t right,uint8_t modes) {
 if(left==padSetting[0] && right==padSetting[1] && modes==hapticModes) return true;
 const uint8_t v[]={2,left,right,modes};
 File f=LittleFS.open(hapticTemp,"w");
 bool ok=f && f.write(v,sizeof v)==sizeof v;
 if(f) f.close();
 if(ok) ok=LittleFS.rename(hapticTemp,hapticPath);
 if(!ok) { LittleFS.remove(hapticTemp); return false; }
 padSetting[0]=left; padSetting[1]=right; hapticModes=modes;
 return true;
}
// Independent versioned record: older firmware leaves it untouched.
static void loadRightPadDefault() {
 rightPadMouse=true;
 if(!fsReady) return;
 File f=LittleFS.open("/right-pad-default","r"); uint8_t v[2]{};
 if(f && f.size()==sizeof v && f.read(v,sizeof v)==sizeof v && v[0]==1 && v[1]<=1)
  rightPadMouse=v[1];
 if(f) f.close();
}
static bool saveRightPadDefault(bool mouse) {
 if(mouse==rightPadMouse) return true;
 const uint8_t v[]={1,uint8_t(mouse)};
 File f=LittleFS.open("/right-pad-default-tmp","w");
 bool ok=f && f.write(v,sizeof v)==sizeof v;
 if(f) f.close();
 if(ok) ok=LittleFS.rename("/right-pad-default-tmp","/right-pad-default");
 if(!ok) { LittleFS.remove("/right-pad-default-tmp"); return false; }
 rightPadMouse=mouse; return true;
}
#ifndef PORT_NO_DIAGNOSTICS
static uint8_t markerMode(const char *path, uint8_t selected) {
 File f=LittleFS.open(path,"r"); uint8_t v=1;
 if(f) { f.read(&v,1); f.close(); }
 if(v==0x80) return selected;
 if(v==0x80+MODE_PS5_GAME) return 0;
 if(v>=0x81 && validMode(v-0x80)) return v-0x80;
 return MODE_DS4_GAME; // legacy one-shot marker
}
#endif
Ps4LogBoot ps4LogBoot(bool pairingRequested, uint8_t selectedMode, bool resumeManual) {
 fsReady=mountLogFS(); loadSettings(); loadHaptics(); loadRightPadDefault();
 clearAuthUpload(); authStored=false;
 if(pairingRequested && fsReady) {
  if(LittleFS.exists(authTemp)) LittleFS.remove(authTemp);
  authStored=loadAuthStatus();
 }
 capturePersonality=selectedMode;
#ifndef PORT_NO_DIAGNOSTICS
 releaseEvents();
 padtrace::ring().reset();
#endif
 webEnabled=false; webConnected=webReceiving=false; webInput={};
 pending=processing=false;
 bootRequested=bootAcked=false;
 memset(response,0,sizeof response);
 response[0]=version; response[3]=Bad;
 if (pairingRequested) return Ps4LogBoot::Pairing;
#ifndef PORT_NO_DIAGNOSTICS
 if (resumeManual && fsReady && LittleFS.exists(inflightPath)) {
  if(captureSpaceStatus(2)!=Ok || !reserveEvents()) return Ps4LogBoot::Normal;
  capturePersonality=MODE_DS4_GAME; // watchdog handoff only occurs for DS4
  return Ps4LogBoot::Capture;
 }
 // A dedicated manual trace takes precedence over automatic USB logging.
 // Its marker is consumed before USB starts; no flash writes while playing.
 if (!resumeManual && fsReady && validMode(selectedMode) &&
     LittleFS.exists(padArmPath) && !LittleFS.exists(padPath)) {
  if(captureSpaceStatus(4)==Ok && padtrace::ring().start(selectedMode)) {
   if(LittleFS.rename(padArmPath,padInflightPath))
    return Ps4LogBoot::PadCapture;
   padtrace::ring().reset();
  }
  return Ps4LogBoot::Normal;
 }
 if (fsReady && LittleFS.exists(armPath)) {
  const uint8_t target=markerMode(armPath,selectedMode);
  if (!target) LittleFS.remove(armPath);
  else if (captureSpaceStatus(2)==Ok && reserveEvents()) {
   if (LittleFS.rename(armPath,inflightPath)) {
    capturePersonality=target; return Ps4LogBoot::Capture;
   }
   releaseEvents();
  }
  // Leave the one-shot armed when allocation or marker promotion fails.
  if(target) return Ps4LogBoot::Normal;
 }
 if (fsReady && validMode(selectedMode) && (autoMask&(1u<<selectedMode)) &&
     LittleFS.exists(autoOnPath) && captureSpaceStatus(2)==Ok && reserveEvents()) {
  if(makeMarker(inflightPath)) return Ps4LogBoot::AutoCapture;
  releaseEvents();
 }
#else
 (void)resumeManual;
#endif
 return Ps4LogBoot::Normal;
}
#ifndef PORT_NO_DIAGNOSTICS
void ps4LogStart() {
 if(!events) return;
 uint32_t irq=save_and_disable_interrupts();
 started=uint32_t(time_us_64()/1000); count=dropped=0; mountedLast=false; inputComplete=false;
 frozen=false; hostNow={}; hostPrevious={}; hostSampled=false;
 hostConnected=false; coreLast=started; coreGapMs=0;
 queued=completed=failed=psQueued=0; lastWindow=started; capturing=true;
 // Publish Start before any USB interrupt can append an event.
 ps4LogEvent(Start,capturePersonality,0,longCapture?900:30);
 restore_interrupts(irq);
}
void ps4LogTask(bool mounted) {
 if (!capturing) return;
 if (mounted!=mountedLast) { mountedLast=mounted; ps4LogEvent(Mount,mounted); }
 const uint32_t now=uint32_t(time_us_64()/1000);
 const uint32_t gap=now-coreLast;
 if (gap>coreGapMs) coreGapMs=gap;
 coreLast=now;
 const uint32_t duration=longCapture?900000u:30000u;
 // Four summaries per window must leave room for USB control events.
 const uint32_t interval=longCapture?15000u:1000u;
 if (now-lastWindow>=interval) flushInputWindow(now);
 if (now-started>=duration) ps4LogFinish(false);
}
void ps4LogFinish(bool manual, bool pairingSave) {
 // Core 0 owns capture state and USB callbacks. Keep the final window,
 // terminal marker and state transition in one IRQ critical section.
 // Nested helpers restore the previous IRQ state; no flash I/O here.
 uint32_t irq=save_and_disable_interrupts();
 if (!capturing) { restore_interrupts(irq); return; }
 const uint32_t now=uint32_t(time_us_64()/1000);
 if (now!=lastWindow) flushInputWindow(now);
 ps4LogEvent(End,manual?(pairingSave?2:1):0);
 capturing=false; frozen=true;
 restore_interrupts(irq);
}
bool ps4LogPersist() {
 if (!frozen || !fsReady || !saveLog()) return false;
 releaseEvents();
 LittleFS.remove(inflightPath);
 return true;
}
#endif
static uint16_t get(uint8_t rid,hid_report_type_t type,uint8_t *buf,uint16_t n) {
 if (!webEnabled || rid!=report || type!=HID_REPORT_TYPE_FEATURE || !buf || n<packet) return 0;
 uint32_t irq=save_and_disable_interrupts();
 memcpy(buf,response,packet);
 // Allow the host to receive the success reply before disconnecting USB.
 if (response[2]==Bootsel && response[3]==Ok && !bootAcked) {
  bootAckMs=uint32_t(time_us_64()/1000);
  bootAcked=true;
 }
 restore_interrupts(irq);
 return packet;
}
static void set(uint8_t rid,hid_report_type_t type,const uint8_t *buf,uint16_t n) {
 if (!webEnabled || rid!=report || type!=HID_REPORT_TYPE_FEATURE || !buf) return;
 if (n==packet+1 && buf[0]==report) { ++buf; --n; }
 if (n!=packet || buf[0]!=version) return;
 uint32_t irq=save_and_disable_interrupts();
 if (!pending && !processing && !bootRequested) {
  memcpy(request,buf,packet); pending=true;
  memset(response,0,packet); response[0]=version; response[1]=buf[1]; response[2]=buf[2]; response[3]=Busy;
 }
 restore_interrupts(irq);
}
void ps4LogWebBegin() {
 TinyUSBDevice.setManufacturerDescriptor("OpenPuck");
 TinyUSBDevice.setProductDescriptor("OpenPuck Configurator");
 // Keep the board's default USB VID/PID; select the vendor usage in WebHID.
 webHid.setReportDescriptor(descriptor,sizeof descriptor);
 webHid.setPollInterval(5);
 webHid.setReportCallback(get,set);
 response[0]=version; response[3]=Bad;
 webEnabled=webHid.begin();
}
static void handle(const uint8_t *q,uint8_t *r) {
 r[0]=version; r[1]=q[1]; r[2]=q[2]; r[3]=Ok;
 if (q[2]==Bootsel) return;
 if (q[2]==Preview) {
  r[4]=webConnected; write32(r+5,webInput.buttons);
  const int16_t axes[]={webInput.lx,webInput.ly,webInput.rx,webInput.ry,
    webInput.lpx,webInput.lpy,webInput.rpx,webInput.rpy,
    webInput.ax,webInput.ay,webInput.az,webInput.gx,webInput.gy,webInput.gz};
  for(unsigned i=0;i<14;++i) { r[9+2*i]=uint8_t(axes[i]); r[10+2*i]=uint8_t(uint16_t(axes[i])>>8); }
  r[37]=webInput.lt; r[38]=webInput.rt;
  // Zero is also the reserved byte in older firmware; encode 0–100 as 1–101.
  r[39]=webConnected && webInput.batteryPercent<=100 ?
   uint8_t(webInput.batteryPercent+1) : 0;
  r[40]=!webConnected?LinkWaiting:webReceiving?LinkReceiving:LinkIdle;
  return;
 }
 if (!fsReady) { r[3]=Io; return; }
 unsigned slot=q[3];
#ifndef PORT_NO_DIAGNOSTICS
 Header h{};
#else
 // A Standard build must not consume or mutate previously saved captures.
 switch(q[2]) {
 case Read: case Arm: case Erase: case Cancel: case Auto: case Settings:
 case PadArm: case PadCancel: case PadRead: case PadErase:
  r[3]=Unsupported; return;
 default: break;
 }
#endif
 switch(q[2]) {
 case Info:
#ifndef PORT_NO_DIAGNOSTICS
  r[4]=LittleFS.exists(armPath);
  r[5]=LittleFS.exists(inflightPath);
  r[6]=LittleFS.exists(autoOnPath);
#endif
  r[7]=255; // bit 6: atomic controller settings; bit 7: experimental PS4 auth backend
  r[54]=gameCubeSwap;
  r[53]=dualTouch;
  r[52]=authStored; // stored container, not console authentication
  write32(r+44,autoMask); r[48]=switchSwap; r[49]=longCapture;
  r[50]=capturePersonality;
#ifndef PORT_NO_DIAGNOSTICS
  r[51]=r[4]?markerMode(armPath,capturePersonality):0;
  r[55]=2; // explicit RAM save
  r[56]=0x80; // bit 7: USB capture can also be saved with pairing shortcut
#else
  r[55]=captureUnavailable;
#endif
  r[57]=1; r[58]=padSetting[0]; r[59]=padSetting[1];
  r[60]=hapticModes; r[61]=1; // additive mode-mask capability
  r[62]=1; // PadInfo supported (also carries right-pad default)
#ifndef PORT_NO_DIAGNOSTICS
  for(unsigned i=0;i<3;++i) {
   bool finished=false;
   if(loadHeader(i,h,&finished)) {
    if(finished) r[56]|=1u<<i;
    write32(r+8+i*12,h.sequence);
    write32(r+12+i*12,sizeof(Header)+h.count*sizeof(Event));
    write32(r+16+i*12,h.dropped);
   }
  }
#endif
  break;
#ifndef PORT_NO_DIAGNOSTICS
 case Read: {
  if(!loadHeader(slot,h)) { r[3]=Bad; break; }
  uint32_t offset=read32(q+4), expected=read32(q+8);
  uint32_t size=sizeof(Header)+h.count*sizeof(Event);
  if(expected!=h.sequence || offset>=size) { r[3]=Bad; break; }
  File f=LittleFS.open(paths[slot],"r");
  uint32_t n=size-offset; if(n>chunk) n=chunk;
  if(!f || !f.seek(offset) || f.read(r+11,n)!=n) r[3]=Io;
  else { r[4]=uint8_t(n); write32(r+5,offset); }
  if(f) f.close();
  break;
 }
 case Arm:
  // Slot 0 preserves the old page's forced DS4 behavior; 0x80 = current.
  if (slot && slot!=0x80 && !validMode(slot)) { r[3]=Bad; break; }
  if (LittleFS.exists(armPath) || LittleFS.exists(padArmPath)) { r[3]=Bad; break; }
  if((r[3]=captureSpaceStatus(2))!=Ok) break;
  if(!makeMarker(armPath,slot==0x80?0x80:uint8_t(0x80+(slot?slot:MODE_DS4_GAME)))) r[3]=Io;
  break;
 case Auto:
  if(slot>1) { r[3]=Bad; break; }
  if(slot) {
   if((r[3]=captureSpaceStatus(2))!=Ok) break;
   if(!makeMarker(autoOnPath)) r[3]=Io;
  } else if(LittleFS.exists(autoOnPath) && !LittleFS.remove(autoOnPath)) r[3]=Io;
  break;
 case Settings: {
  const uint32_t m=read32(q+4), flags=read32(q+8);
  if (!m || (m&~uint32_t(modeMask)) || flags>3) { r[3]=Bad; break; }
  if (!saveSettings(uint16_t(m),flags&1,flags&2,dualTouch,gameCubeSwap)) r[3]=Io;
  break;
 }
#endif
 case DualTouch:
  if (slot>PS_TOUCH_CROSSED) r[3]=Bad;
  else if (!saveSettings(autoMask,switchSwap,longCapture,uint8_t(slot),gameCubeSwap)) r[3]=Io;
  break;
 case ControllerSettings: {
  const uint32_t flags=read32(q+4);
  if (slot>PS_TOUCH_CROSSED || flags>3) { r[3]=Bad; break; }
  if (!saveSettings(autoMask,flags&1,longCapture,uint8_t(slot),flags&2)) r[3]=Io;
  break;
 }
 case RightPadDefault:
  if(slot>1 || read32(q+4) || read32(q+8)) r[3]=Bad;
  else if(!saveRightPadDefault(slot!=0)) r[3]=Io;
  break;
 case HapticSettings:
 case HapticModeSettings: {
  const uint32_t right=read32(q+4), mask=read32(q+8);
  const bool legacy=q[2]==HapticSettings;
  if (!pad_haptics::validSetting(uint8_t(slot)) || right>7 ||
      !pad_haptics::validSetting(uint8_t(right)) ||
      (legacy ? mask!=0 : mask>pad_haptics::allModes)) r[3]=Bad;
  else if (!saveHaptics(uint8_t(slot),uint8_t(right),legacy?hapticModes:uint8_t(mask))) r[3]=Io;
  break;
 }
 case PadInfo: {
  if(slot || read32(q+4) || read32(q+8)) { r[3]=Bad; break; }
  r[36]=1; r[37]=rightPadMouse; // additive right-pad default capability
#ifndef PORT_NO_DIAGNOSTICS
  r[38]=1; r[39]=captureSpace();
  padtrace::Header ph{}; padtrace::EventHeader pe{};
  r[4]=LittleFS.exists(padArmPath);
  r[5]=LittleFS.exists(padInflightPath);
  r[6]=LittleFS.exists(padPath);
  r[7]=r[6] && loadPadHeader(ph,pe);
  if(r[7]) {
   write32(r+8,padtrace::wireSize(ph,pe));
   write32(r+12,ph.count); write32(r+16,ph.overwritten);
   write32(r+20,ph.mode);
   write32(r+24,ph.magic); write32(r+28,pe.count); write32(r+32,pe.overwritten);
  }
#endif
  break;
 }
#ifndef PORT_NO_DIAGNOSTICS
 case PadArm:
  if(slot || read32(q+4) || read32(q+8) || LittleFS.exists(padPath) ||
     LittleFS.exists(padArmPath) || LittleFS.exists(armPath)) { r[3]=Bad; break; }
  if((r[3]=captureSpaceStatus(4))!=Ok) break;
  if(!makeMarker(padArmPath)) r[3]=Io;
  break;
 case PadCancel:
  if(slot || read32(q+4) || read32(q+8)) { r[3]=Bad; break; }
  if(LittleFS.exists(padArmPath) && !LittleFS.remove(padArmPath)) r[3]=Io;
  break;
 case PadRead: {
  padtrace::Header ph{}; padtrace::EventHeader pe{};
  if(slot || !loadPadHeader(ph,pe)) { r[3]=Bad; break; }
  const uint32_t offset=read32(q+4), size=padtrace::wireSize(ph,pe);
  if(read32(q+8)!=size || offset>=size) { r[3]=Bad; break; }
  const uint32_t n=size-offset>chunk?chunk:size-offset;
  File f=LittleFS.open(padPath,"r");
  if(!f || !f.seek(offset) || f.read(r+11,n)!=n) r[3]=Io;
  else { r[4]=uint8_t(n); write32(r+5,offset); }
  if(f) f.close();
  break;
 }
 case PadErase:
  if(slot || read32(q+4) || read32(q+8) || LittleFS.exists(padArmPath)) {
   r[3]=Bad; break;
  }
  { const char *const files[]={padPath,padTemp,padInflightPath};
    for(auto p:files) if(LittleFS.exists(p) && !LittleFS.remove(p)) r[3]=Io; }
  break;
#endif
 case AuthBegin: {
  clearAuthUpload();
  const uint32_t n=read32(q+4);
  if(slot || !ps4cred::validSize(n)) { r[3]=Bad; break; }
  authExpected=n; authLast=uint32_t(time_us_64()/1000);
  break;
 }
 case AuthChunk: {
  const uint32_t off=read32(q+4);
  if(!authExpected || !slot || slot>ps4cred::chunk ||
     off!=authReceived || slot>authExpected-authReceived) {
   clearAuthUpload(); r[3]=Bad; break;
  }
  memcpy(authData+off,q+12,slot); authReceived+=slot;
  authLast=uint32_t(time_us_64()/1000);
  write32(r+4,authReceived);
  break;
 }
 case AuthCommit:
  if(slot || !authExpected || authReceived!=authExpected ||
     !ps4cred::valid(authData,authExpected)) r[3]=Bad;
  else if(!saveAuth()) r[3]=Io;
  else authStored=true;
  clearAuthUpload();
  break;
 case AuthCancel:
  clearAuthUpload();
  break;
 case AuthErase:
  clearAuthUpload();
  if(LittleFS.exists(authTemp) && !LittleFS.remove(authTemp)) r[3]=Io;
  if(LittleFS.exists(authPath) && !LittleFS.remove(authPath)) r[3]=Io;
  authStored=loadAuthStatus();
  break;
#ifndef PORT_NO_DIAGNOSTICS
 case Cancel:
  if(LittleFS.exists(armPath) && !LittleFS.remove(armPath)) r[3]=Io;
  break;
 case Erase:
  for(auto p:paths) if(LittleFS.exists(p) && !LittleFS.remove(p)) r[3]=Io;
  if(LittleFS.exists(tempPath) && !LittleFS.remove(tempPath)) r[3]=Io;
  if(LittleFS.exists(inflightPath) && !LittleFS.remove(inflightPath)) r[3]=Io;
  break;
#endif
 default: r[3]=Bad;
 }
}
void ps4LogWebTask() {
 if (!webEnabled) return;
 if(authExpected && uint32_t(time_us_64()/1000)-authLast>=30000) clearAuthUpload();
 if (bootRequested) {
  uint32_t irq=save_and_disable_interrupts();
  const uint32_t now=uint32_t(time_us_64()/1000);
  const bool reboot=bootAcked && now-bootAckMs>=300;
  if(reboot || (!bootAcked && now-bootRequestMs>=8000)) {
   bootRequested=bootAcked=false;
   response[3]=Bad;
  }
  restore_interrupts(irq);
  if(reboot) reset_usb_boot(0,0);
  return;
 }
 uint8_t q[packet],r[packet]{};
 uint32_t irq=save_and_disable_interrupts();
 if(!pending) { restore_interrupts(irq); return; }
 memcpy(q,request,packet); ps4cred::wipe(request,packet); pending=false; processing=true;
 restore_interrupts(irq);
 handle(q,r);
 irq=save_and_disable_interrupts();
 if(q[2]==Bootsel && r[3]==Ok) {
  bootRequested=true;
  bootAcked=false;
  bootRequestMs=uint32_t(time_us_64()/1000);
 }
 memcpy(response,r,packet); processing=false; restore_interrupts(irq);
 ps4cred::wipe(q,packet);
}
#endif

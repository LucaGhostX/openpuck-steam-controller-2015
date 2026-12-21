#include "steam_host.h"
#include "pad_trace.h"
#include "pad_haptics.h"
#include "config.h"
#include "input_state.h"
#include "battery.h"
#include <Adafruit_TinyUSB.h>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
extern "C" void tuh_hid_mount_cb(uint8_t, uint8_t, const uint8_t *, uint16_t);
extern "C" void tuh_hid_umount_cb(uint8_t, uint8_t);
extern "C" void tuh_hid_report_received_cb(uint8_t, uint8_t, const uint8_t *, uint16_t);
extern "C" void tuh_hid_set_report_complete_cb(uint8_t, uint8_t, uint8_t, uint8_t, uint16_t);
static uint32_t now = 0;
static uint16_t product = 0x1142;
static bool busy = false, reject = false;
static uint8_t currentAddr, currentItf;
static unsigned publications = 0, pairRequests = 0;
static PuckInput latest{};
static bool latestConnected = false;
static InputSnapshot latestSnapshot{};
static std::vector<std::array<uint8_t,64>> commands;
uint32_t millis() { return now; }
uint32_t micros() { return now * 1000; }
bool tuh_vid_pid_get(uint8_t, uint16_t *vid, uint16_t *pid) { *vid = 0x28de; *pid = product; return true; }
bool tuh_hid_itf_get_info(uint8_t, uint8_t itf, tuh_itf_info_t *info) { info->desc.bInterfaceNumber = itf; return true; }
bool tuh_hid_receive_report(uint8_t, uint8_t) { return true; }
bool tuh_hid_receive_ready(uint8_t, uint8_t) { return false; }
bool tuh_hid_set_report(uint8_t addr, uint8_t itf, uint8_t id, uint8_t type, void *report, uint16_t len)
{
 assert(!busy && id == 0 && type == HID_REPORT_TYPE_FEATURE && len == 64);
 if (reject) return false;
 currentAddr = addr; currentItf = itf; busy = true;
 std::array<uint8_t,64> bytes{};
 memcpy(bytes.data(), report, len); commands.push_back(bytes);
 return true;
}
void steamHostPublish(const PuckInput &in, bool connected, uint8_t request, uint32_t reportMs, bool physical)
{
 latest = in;
 latestConnected = connected;
 latestSnapshot.connected=connected;
 latestSnapshot.report_ms=reportMs;
 latestSnapshot.physical_report=physical;
 if (connected) ++publications;
 if (request==REQUEST_WEB_PAIRING) ++pairRequests;
}
static void tick(uint32_t delta = 0) { now += delta; steamHostTask(); }
static void complete(bool ok = true)
{
 assert(busy); busy = false;
 tuh_hid_set_report_complete_cb(currentAddr, currentItf, 0, HID_REPORT_TYPE_FEATURE, ok ? 64 : 0);
}
static void event(uint8_t val, uint8_t itf = 1)
{
 const uint8_t data[] = {1,0,3,1,val};
 tuh_hid_report_received_cb(1,itf,data,sizeof data);
}
static void input(uint8_t itf = 1)
{
 uint8_t data[64] = {1,0,1,60};
 data[8] = 128; data[9] = 1; data[10] = 8; data[11] = 42;
 data[33] = 0x40; // +1 g on raw Z
 data[34] = 0x34; data[35] = 0x12;
 tuh_hid_report_received_cb(1,itf,data,sizeof data);
}
static void expect(std::initializer_list<uint8_t> prefix)
{
 assert(busy && !commands.empty());
 std::array<uint8_t,64> expected{};
 unsigned i = 0; for (auto v : prefix) expected[i++] = v;
 assert(commands.back() == expected);
}
int main()
{
 steamHostBegin(); assert(steamHostStats().initialized);
 // Keyboard interface ignored; empty wireless slot retains legacy clear only.
 tuh_hid_mount_cb(1,0,nullptr,0); tick(); assert(commands.empty());
 tuh_hid_mount_cb(1,1,nullptr,0); tick(); expect({0x81}); complete();
 tick(100); assert(!busy && commands.size() == 1);
 // Actual connection and first input trigger the full sequence. Raw inputs continue.
 event(2); input(); tick(); expect({0x81}); complete();
 assert(publications == 1 && (latest.buttons & TB_A) && (latest.buttons & TB_DUP) && latest.lt == 42);
 tick(19); assert(!busy); tick(1); expect({0x87,3,8,7,0});
 input(); assert(publications == 2 && latest.az == 16384 && latest.gx == 0x1234);
 assert(latest.imuTimestampUs == micros()); complete();
 tick(19); assert(!busy); tick(1); expect({0x87,3,0x30,0x18,0});
 complete(); tick(250);
 assert(steamHostStats().unlocks == 1 && steamHostStats().imuConfigs == 1);
 assert(steamHostStats().imuReports == 2);
 for (int i=0;i<20;++i) { input(); tick(10); }
 assert(commands.size() == 4 && !busy);
 // Reconnection during in-flight clear requests a new clear, not a stale second step.
 event(1); event(2); tick(); expect({0x81}); input(); complete();
 tick(); expect({0x81}); complete(); tick(20); expect({0x87,3,8,7,0});
 // Failed right-pad commands are retried at 100ms and limited to 3 attempts.
 complete(false); tick(99); assert(!busy); tick(1); expect({0x87,3,8,7,0});
 complete(false); tick(100); expect({0x87,3,8,7,0}); complete(false);
 // Still try IMU if the mouse setting exhausts retries. IMU also has a limit.
 tick(20); expect({0x87,3,0x30,0x18,0}); complete(false);
 tick(99); assert(!busy); tick(1); expect({0x87,3,0x30,0x18,0}); complete(false);
 tick(100); expect({0x87,3,0x30,0x18,0}); complete(false);
 tick(500); assert(!busy); const auto count = commands.size();
 input(); tick(500); assert(commands.size() == count);
 // New session can try again; queue refusal does not block input or send a storm.
 event(1); input(); tick(); expect({0x81}); complete();
 reject = true; tick(20); tick(100); tick(100); // three failed queue attempts for right-pad
 tick(20); tick(100); tick(100); // three failed queue attempts for IMU
 reject = false; tick(100);
 assert(!busy && commands.size() == count + 1);
 // New attach wired: all three stages do not require a hotplug event.
 tuh_hid_umount_cb(1,1); product = 0x1102;
 tuh_hid_mount_cb(1,2,nullptr,0); tick(); expect({0x81}); complete();
 tick(20); expect({0x87,3,8,7,0}); complete();
 tick(20); expect({0x87,3,0x30,0x18,0}); complete();
 // Detach between commands cancels the unsent setting.
 tuh_hid_umount_cb(1,2); tuh_hid_mount_cb(1,2,nullptr,0); tick(); expect({0x81});
 complete(); tuh_hid_umount_cb(1,2); tick(250); assert(!busy);
 // The left-axis sample cache must not survive timeout or a fast reconnect.
 product = 0x1142;
 tuh_hid_mount_cb(1,1,nullptr,0);
 uint8_t mixed[64] = {1,0,1};
 mixed[10] = 0x80; mixed[16] = 0x34; mixed[17] = 0x12;
 tuh_hid_report_received_cb(1,1,mixed,sizeof mixed); assert(latest.lx == 4755);
 mixed[10] = 0x88; mixed[16] = 0x78; mixed[17] = 0x56;
 tuh_hid_report_received_cb(1,1,mixed,sizeof mixed);
 assert(latest.lx == 4755 && latest.lpx == 0x5678);
 event(1); event(2);
 tuh_hid_report_received_cb(1,1,mixed,sizeof mixed);
 assert(latest.lx == 0 && latest.lpx == 0x5678);
 mixed[10] = 0x80; tuh_hid_report_received_cb(1,1,mixed,sizeof mixed);
 assert(latest.lx == 22588);
 tick(301);
 assert(!latest.ax && !latest.ay && !latest.az && !latest.gx && !latest.gy && !latest.gz);
 mixed[10] = 0x88; tuh_hid_report_received_cb(1,1,mixed,sizeof mixed);
 assert(latest.lx == 0 && latest.lpx == 0x5678);
 // Unplug/reconnect during IMU configuration must start a fresh sequence.
 tick(); expect({0x81}); complete(); tick(20); expect({0x87,3,8,7,0}); complete();
 tick(20); expect({0x87,3,0x30,0x18,0}); event(1); event(2); input(); complete();
 tick(); expect({0x81}); complete(); tick(20); expect({0x87,3,8,7,0}); complete();
 tick(20); expect({0x87,3,0x30,0x18,0}); complete();
 input(); assert(latest.az == 16384 && latest.gx == 0x1234);
 assert(latestSnapshot.receivingPhysicalInput(now));
 assert(latestSnapshot.receivingPhysicalInput(now+299));
 assert(!latestSnapshot.receivingPhysicalInput(now+300));
 tick(301);
 assert(latestConnected && latest.az == 16384 && !latest.gx && !latest.buttons && !latest.lt);
 assert(!latestSnapshot.receivingPhysicalInput(now));
 const auto idleTimeouts = steamHostStats().timeouts;
 for (int i=0;i<600;++i) { tick(100); assert(!latestSnapshot.receivingPhysicalInput(now)); }
 assert(latestConnected && latest.az == 16384 && !latest.gx && !latest.buttons);
 assert(steamHostStats().timeouts == idleTimeouts);
 input(); assert(latest.gx == 0x1234);
 assert(latestSnapshot.receivingPhysicalInput(now));
 tick(301); event(1);
 assert(!latestConnected && !latest.az && !latest.gx && !latest.imuTimestampUs);
 assert(!latestSnapshot.receivingPhysicalInput(now));
 input(); tick(301); if (busy) complete();
 tuh_hid_umount_cb(1,1);
 assert(!latestConnected && !latest.az && !latest.gx && !latest.imuTimestampUs);
 assert(!latestSnapshot.receivingPhysicalInput(now));
#ifdef PORT_PS4_LOG
 // Pairing from the actual host callback: one second, one audible command,
 // then wait for the control transfer and playback before publishing reboot.
 tuh_hid_mount_cb(1,1,nullptr,0); event(2); input(); tick(); expect({0x81}); complete();
 tick(20); expect({0x87,3,8,7,0}); complete(); tick(20); expect({0x87,3,0x30,0x18,0}); complete();
 uint8_t chord[64]={1,0,1}; chord[9]=0xd0;
 auto reportChord=[&](uint32_t delta){now+=delta; tuh_hid_report_received_cb(1,1,chord,sizeof chord); steamHostTask();};
 auto hold=[&](){reportChord(0); for(int i=0;i<100;++i) reportChord(10);};
#ifndef PORT_NO_DIAGNOSTICS
 auto &pairTrace=padtrace::ring();
 assert(pairTrace.start(MODE_XBOX));
#endif
 const auto before=commands.size(); reportChord(0);
 for(int i=0;i<99;++i) reportChord(10);
 assert(!pairRequests && commands.size()==before);
#ifndef PORT_NO_DIAGNOSTICS
 assert(pairTrace.provisional && pairTrace.count==1);
#endif
 reportChord(10); expect({0x8f,8,1,0xf4,1,0xf4,1,100,0,0}); assert(!pairRequests);
 reportChord(10); assert(!pairRequests); complete();
 chord[9]=0; reportChord(149); assert(!pairRequests);
 reportChord(1); assert(pairRequests==1 && commands.size()==before+1);
#ifndef PORT_NO_DIAGNOSTICS
 assert(pairTrace.frozen && !pairTrace.provisional && pairTrace.count==1);
 pairTrace.reset();
#endif
 // A failed enqueue is bounded; pairing still works with a silent controller.
 chord[9]=0xd0; reject=true; hold(); assert(pairRequests==1 && !busy);
 for(int i=0;i<49;++i) { reportChord(10); }
 assert(pairRequests==1);
 reportChord(10); assert(pairRequests==2 && !busy); reject=false;
 chord[9]=0; reportChord(10);
 // Disconnect before the confirmation finishes cancels the pending reboot.
 chord[9]=0xd0; hold(); assert(busy && pairRequests==2); event(1); complete();
 chord[9]=0; reportChord(10); // starts a fresh unlock sequence
 if(busy) complete();
 for(int i=0;i<60;++i) {reportChord(10); if(busy) complete();}
 assert(pairRequests==2);
 tuh_hid_umount_cb(1,1);
#endif
 // Real host path: no pulses during unlock, finite pulse after actual
 // movement, no second submission while a feature transfer is outstanding.
 steamHostSetHaptics(MODE_DS4_GAME,pad_haptics::defaultSetting,pad_haptics::defaultSetting);
 steamHostSetDualTouch(PS_TOUCH_SHARED);
 tuh_hid_mount_cb(1,1,nullptr,0); event(2); input(); tick(); expect({0x81}); complete();
 tick(20); expect({0x87,3,8,7,0}); complete();
 tick(20); expect({0x87,3,0x30,0x18,0}); complete();
 uint8_t motion[64]={1,0,1};motion[10]=0x19;
 auto move=[&](uint16_t l,uint16_t r,uint32_t dt=8){
  motion[16]=l;motion[17]=l>>8;motion[20]=r;motion[21]=r>>8;
  now+=dt;tuh_hid_report_received_cb(1,1,motion,sizeof motion);steamHostTask();
 };
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
 assert(padtrace::ring().start(MODE_DS4_GAME));
#endif
 move(0,0); assert(!busy); // first contact
 move(2000,2000); expect({0x8f,8,1,200,0,0xa0,0xf,1,0,247});
 const auto hapticCount=commands.size();
 move(4000,4000);assert(commands.size()==hapticCount);complete();
 tick(4);expect({0x8f,8,0,200,0,0xa0,0xf,1,0,247});complete();
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
 auto &pulseTrace=padtrace::ring();
 assert(pulseTrace.eventCount==4);
 const auto &pulse=pulseTrace.eventAt(0);
 assert(pulse.kind==padtrace::HapticSubmit&&pulse.a==1&&pulse.b==1&&
        pulse.x==200&&pulse.y==4000&&pulse.z==1&&pulse.c==247);
 assert(pulseTrace.eventAt(1).kind==padtrace::HapticComplete);
 pulseTrace.reset();
#endif
 // The remaining left tick is discarded on leaving the Sony touch layer.
 motion[10]=0x18;move(6000,4000,20);assert(!busy);
 move(8000,4000,20);assert(!busy); // D-pad movement / stationary right pad
 motion[10]=0x1c;move(8000,4000,20);assert(!busy); // physical click only
 motion[10]=0x18;move(8000,6000,20);
#ifdef OPENPUCK_M04C_FALLBACK
 expect({0x8f,8,0,200,0,0xa0,0xf,1,0,250});complete(false);
#else
 // M06 accumulates filtered movement, not the raw displacement.
 assert(!busy);
 for (uint16_t r=8000; r<=24000 && !busy; r+=2000) move(8000,r,20);
 assert(busy && commands.back()[0]==0x8f && commands.back()[2]==0);
 const uint16_t stopped=latest.rpx;
 complete(false);
 motion[10]=0;move(8000,stopped,20);
 tuh_hid_umount_cb(1,1);
#endif
#ifdef OPENPUCK_M04C_FALLBACK
 move(8000,6000,20);assert(!busy); // failed impulse not replayed
 motion[10]=0x19;move(8000,6000,20);move(10000,8000,20);assert(busy);
 event(1);complete();tick(20);assert(!busy); // queued other pad cancelled
 tuh_hid_umount_cb(1,1);
#endif
 // The counter gate is scoped to relative motion, not whole HID packets.
 steamHostSetHaptics(MODE_XBOX,1,1);
 steamHostSetDualTouch(PS_TOUCH_SINGLE);
 tuh_hid_mount_cb(1,1,nullptr,0);
 uint8_t seqReport[64]={1,0,1};
 auto sendSeq=[&](uint16_t seq,int16_t x,bool touching,uint32_t dt=8){
  seqReport[4]=seq;seqReport[5]=seq>>8;seqReport[10]=touching?16:0;
  seqReport[20]=uint16_t(x);seqReport[21]=uint16_t(x)>>8;
  now+=dt;tuh_hid_report_received_cb(1,1,seqReport,sizeof seqReport);
 };
#ifndef PORT_NO_DIAGNOSTICS
 assert(!padtrace::ring().active && !padtrace::ring().count);
 assert(padtrace::ring().start(MODE_XBOX));
#endif
 sendSeq(100,0,true);
 for(uint16_t i=1;i<=12;++i) sendSeq(100+i,i*1000,true);
 const auto heldX=latest.rx; assert(heldX>0);
 seqReport[8]=128; sendSeq(112,12000,true,4);
 assert(latest.rx==heldX && (latest.buttons&TB_A));
 sendSeq(113,13000,true,4); assert(latest.rx>0);
 sendSeq(114,13000,false); assert(latest.rx>0);
 sendSeq(114,13000,false); assert(latest.rx>0);
 sendSeq(115,-20000,true); assert(!latest.rx && !latest.ry);
#ifndef PORT_NO_DIAGNOSTICS
 auto &trace=padtrace::ring();
 assert(trace.count==18);
 assert(trace.at(0).sequence==100 && (trace.at(0).flags&padtrace::NewSource));
 assert(trace.at(12).rawX==12000 && trace.at(12).stickX==heldX &&
        trace.at(12).velocityX>0 && trace.at(12).elapsedUs==8000);
 assert(trace.at(12).sampleUs==8000 && trace.at(12).rawVelocityX==1000 &&
        trace.at(12).filteredX>0);
 assert(!trace.at(13).sampleUs);
 assert(trace.at(13).sequence==112 && trace.at(13).elapsedUs==4000 &&
        (trace.at(13).flags&padtrace::Duplicate) && trace.at(13).stickX==heldX);
 assert((trace.at(15).flags&padtrace::Coast) && !(trace.at(15).flags&padtrace::Touch));
 assert(trace.at(17).rawX==-20000 && !trace.at(17).stickX &&
        (trace.at(17).flags&padtrace::Gesture));
 // Freeze at the first sample of the existing pairing chord, before
 // its one-second hold and tone can overwrite motion evidence.
 seqReport[8]=0;seqReport[9]=0xd0;sendSeq(116,-20000,false);
 assert(trace.frozen && !trace.active && trace.count==19 &&
        (trace.at(18).flags&padtrace::PairingHold));
 assert(trace.provisional);
 seqReport[9]=0;sendSeq(117,0,true);
 assert(trace.active && !trace.frozen && !trace.provisional && trace.count==20);
 assert(trace.at(19).sequence==117);
 seqReport[9]=0xd0;sendSeq(118,0,false);
 assert(trace.provisional && trace.count==21);
 sendSeq(119,0,false,150); // interrupted hold restarts at a fresh sample
 assert(trace.provisional && trace.count==22);
 tuh_hid_umount_cb(1,1);
 assert(trace.active && !trace.provisional && trace.count==23);
 assert(trace.at(22).flags&padtrace::Disconnected);
 trace.freeze(); trace.resumePairing();
 assert(trace.frozen && !trace.active);
 // A timeout/unmount before freezing is recorded as a boundary.
 assert(trace.start(MODE_XBOX));
 tuh_hid_mount_cb(1,1,nullptr,0);sendSeq(118,0,true);
 tuh_hid_umount_cb(1,1);
 assert(trace.count==2 && (trace.at(1).flags&padtrace::Disconnected));
 trace.reset();
#else
 tuh_hid_umount_cb(1,1);
#endif
 // Battery reports must neither publish motion nor affect connection state.
 product = 0x1142;
 tuh_hid_mount_cb(1,1,nullptr,0);
 tuh_hid_mount_cb(1,3,nullptr,0);
 event(2); input(); assert(latest.batteryPercent == battery::unknown);
 auto status = [&](uint8_t pct, uint8_t itf = 1, uint16_t len = 64,
                   uint8_t payload = 11) {
  uint8_t data[64] = {1,0,4,payload,3,1};
  data[14] = pct;
  tuh_hid_report_received_cb(1,itf,data,len);
 };
 const auto beforeStatus = publications;
 status(67);
 assert(publications == beforeStatus && latestConnected);
 status(11,3); // a separate dongle channel cannot overwrite selected input
 status(255); status(0,1,14); status(0,1,64,10);
 input(); assert(latest.batteryPercent == 67 && (latest.buttons & TB_A));
 tick(300); assert(latestConnected && latest.batteryPercent == 67 &&
                   latest.buttons == 0);
 status(12); tick(100);
 assert(latestConnected && latest.batteryPercent == 12 && latest.buttons == 0);
 input(); assert(latest.batteryPercent == 12);
 status(0); input(); assert(latest.batteryPercent == 0);
 event(1); assert(!latestConnected && latest.batteryPercent == battery::unknown);
 event(2); input(); assert(latest.batteryPercent == battery::unknown);
 status(90); input(); assert(latest.batteryPercent == 90);
 tuh_hid_umount_cb(1,1); assert(!latestConnected);
 tuh_hid_mount_cb(1,1,nullptr,0); input();
 assert(latest.batteryPercent == battery::unknown);
 tuh_hid_umount_cb(1,1); tuh_hid_umount_cb(1,3);
 tick(250);
 const auto hs=steamHostStats();
 assert(hs.rawReports>=hs.reports&&hs.mounts>=2&&hs.unmounts>=2);
 assert(hs.connects>0&&hs.disconnects>0&&hs.timeouts>0);
 assert(hs.maxTaskGapMs>=300&&hs.unlockRequests>=hs.unlocks);
 assert(hs.lastTaskMs==now);
 puts("steam_host: Lizard and IMU sequences, filters, live input, reconnect, retry limits, detach PASS");
}

#include "steam2015.h"
#include "config.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <initializer_list>
#include <utility>
#include <algorithm>
static uint8_t r[64];
static PuckInput in;
static uint8_t req;
static Steam2015Decoder d;
static void fresh() { memset(r,0,sizeof r); r[0]=r[2]=1; d={}; }
static void axis(int i,int16_t v) { r[i]=uint16_t(v)&255; r[i+1]=uint16_t(v)>>8; }
static void run(uint32_t dt=8000) { assert(d.decode(r,sizeof r,in,req,dt)); }
int main() {
 fresh(); assert(!d.decode(r,23,in,req)); r[2]=3; assert(!d.decode(r,64,in,req));
 // Raw IMU uses signed LE16 at offsets 28..39. Short packets remain valid input.
 fresh(); axis(28,-16384); axis(30,256); axis(32,16384);
 axis(34,-12345); axis(36,-32768); axis(38,8192); run();
 assert(in.ax==-16384 && in.ay==256 && in.az==16384);
 assert(in.gx==-12345 && in.gy==32767 && in.gz==8192);
 for (uint16_t size=24; size<40; ++size) {
  assert(d.decode(r,size,in,req));
  assert(!in.ax && !in.ay && !in.az && !in.gx && !in.gy && !in.gz);
 }
 assert(d.decode(r,40,in,req) && in.az==16384 && in.gz==8192);
 r[2]=3; assert(!d.decode(r,64,in,req));
 fresh(); r[8]=255; r[9]=0xAF; r[10]=0x57; r[11]=19; r[12]=255; axis(16,-32768); axis(18,32767); run();
 assert((in.buttons & (TB_A|TB_B|TB_X|TB_Y|TB_LB|TB_RB|TB_L2|TB_R2))==(TB_A|TB_B|TB_X|TB_Y|TB_LB|TB_RB|TB_L2|TB_R2));
 assert((in.buttons & (TB_DUP|TB_DDN|TB_DRT|TB_DLF|TB_L4|TB_R4|TB_STEAM|TB_L3|TB_R3|TB_LPADC|TB_RPADC|TB_RPADT))==(TB_DUP|TB_DDN|TB_DRT|TB_DLF|TB_L4|TB_R4|TB_STEAM|TB_L3|TB_R3|TB_RPADC|TB_RPADT));
 assert(in.lt==19 && in.rt==255 && in.lx==-32768 && in.ly==32767);
 fresh(); r[9]=1; r[10]=8; axis(16,6001); axis(18,7000); run(); assert((in.buttons&(TB_DUP|TB_DRT))==(TB_DUP|TB_DRT)); assert(in.lx==0 && in.ly==0 && in.lpx==6001 && in.lpy==7000); r[10]=0x88; run(); assert(in.lx==0 && in.ly==0);
 fresh(); r[9]=1; r[10]=8; axis(16,6000); run(); assert(!(in.buttons&TB_DRT));
 fresh(); r[9]=2; r[10]=8; axis(16,10000); axis(18,-6001); run(); assert(in.buttons&TB_DDN);
 // Four quadrants, both cardinal starting directions and hardware diagonal.
 const uint32_t directions = TB_DUP|TB_DDN|TB_DRT|TB_DLF;
 for (int sx : {-1,1}) for (int sy : {-1,1}) {
  const uint8_t h = sx > 0 ? 2 : 4, v = sy > 0 ? 1 : 8;
  const uint32_t hb = sx > 0 ? TB_DRT : TB_DLF, vb = sy > 0 ? TB_DUP : TB_DDN;
  fresh(); r[10]=8; r[9]=h; axis(16,sx*24000); axis(18,sy*7000); run();
  assert((in.buttons & directions)==hb);
  r[9]=h|v; run(); assert((in.buttons & directions)==hb);
  r[9]=v; axis(16,sx*7000); axis(18,sy*24000); run(); assert((in.buttons & directions)==vb);
  r[9]=h|v; run(); assert((in.buttons & directions)==vb);
  axis(16,sx*24000); axis(18,sy*20000);
  for (uint8_t raw : {h,v,uint8_t(h|v)}) { r[9]=raw; run(); assert((in.buttons & directions)==(hb|vb)); }
  // No synthetic direction on touch alone. No filter on a non-pad report.
  r[9]=0; run(); assert(!(in.buttons & directions));
  r[10]=0; r[9]=h|v; axis(16,sx*24000); axis(18,sy*7000); run(); assert((in.buttons & directions)==(hb|vb));
 }
 // Interleaved packets: keep each physical axis pair independent. Pad left,
 // stick right/up, then changing stick while the pad remains held.
 fresh(); r[10]=0; axis(16,12345); axis(18,9000); run();
 r[10]=0x88; r[9]=4; axis(16,-24000); axis(18,-7000); run();
 assert(in.lx==12597 && in.ly==9184 && in.lpx==-24000 && in.lpy==-7000);
 assert((in.buttons & directions)==TB_DLF && (in.buttons & TB_LPADT));
 r[10]=0x80; axis(16,16000); axis(18,16000); run();
 assert(in.lx==16327 && in.ly==16327 && in.lpx==-24000 && in.lpy==-7000);
 assert((in.buttons & directions)==TB_DLF && (in.buttons & TB_LPADT));
 r[10]=0x88; axis(16,-24000); axis(18,-20000); run();
 assert(in.lx==16327 && in.ly==16327 && (in.buttons & directions)==(TB_DLF|TB_DDN));
 r[10]=0x80; axis(16,0); axis(18,0); run();
 assert(!in.lx && !in.ly && (in.buttons & directions)==(TB_DLF|TB_DDN));
 r[10]=8; run(); assert(!in.lx && !in.ly);
 r[10]=0; r[9]=0; axis(16,-5000); axis(18,3000); run();
 assert(in.lx==-5102 && in.ly==3061 && !in.lpx && !in.lpy && !(in.buttons & TB_LPADT));
 // No known pad sample at start: never derive a diagonal from stick data.
 fresh(); r[10]=0x80; r[9]=4; axis(16,20000); axis(18,-20000); run();
 assert(in.lx==20408 && in.ly==-20408 && !in.lpx && !in.lpy && (in.buttons & directions)==TB_DLF);
 d.resetLeftAxes(); r[10]=0x88; axis(16,-22000); axis(18,0); run();
 assert(!in.lx && !in.ly && in.lpx==-22000);
 // Both controls and a stick click: no coordinate leakage even when L3 is set.
 r[10]=0xc0; axis(16,2000); axis(18,3000); run();
 r[10]=0xc8; axis(16,-22000); axis(18,8000); run();
 assert(in.lx==2041 && in.ly==3061 && (in.buttons & TB_L3));
 // No-pad reports may encode L3 through the pad-click bit, with or without
 // the explicit stick-click bit. Touch and shared-axis reports retain a real click.
 for (uint8_t raw : {uint8_t(0x02),uint8_t(0x40),uint8_t(0x42)}) {
  fresh(); r[10]=raw; run();
  assert((in.buttons&(TB_L3|TB_LPADC|TB_LPADT))==TB_L3);
 }
 for (uint8_t raw : {uint8_t(0x0a),uint8_t(0x82),uint8_t(0x8a),uint8_t(0xca)}) {
  fresh(); r[10]=raw; run();
  assert((in.buttons&(TB_LPADC|TB_LPADT))==(TB_LPADC|TB_LPADT));
  assert(bool(in.buttons&TB_L3)==bool(raw&0x40));
  r[10]=0x42; run();
  assert((in.buttons&(TB_L3|TB_LPADC|TB_LPADT))==TB_L3);
  r[10]=0; run(); assert(!(in.buttons&(TB_L3|TB_LPADC|TB_LPADT)));
 }
 // Left stick reaches each axis endpoint at 98% of travel, without
 // altering the cached raw sample or the square output range.
 fresh();
 for (int sign : {-1,1}) {
  const int full=sign<0 ? -32768 : 32767;
  axis(16,sign*32000); axis(18,sign*16000); run();
  assert(in.lx==sign*32653 && in.ly==sign*16327);
  axis(16,sign*32113); axis(18,sign*32113); run();
  assert(in.lx==full && in.ly==full);
  r[10]=0x88; axis(16,123); axis(18,-456); run();
  assert(in.lx==full && in.ly==full && in.lpx==123 && in.lpy==-456);
  r[10]=0; axis(16,0); axis(18,0); run(); assert(!in.lx && !in.ly);
 }
 // Ratio boundary and signed coordinate limits.
 fresh(); r[10]=8; r[9]=4; axis(16,-30000); axis(18,-17999); run(); assert((in.buttons & directions)==TB_DLF);
 axis(18,-18001); run(); assert((in.buttons & directions)==(TB_DLF|TB_DDN));
 axis(16,-32768); axis(18,-32768); run(); assert((in.buttons & directions)==(TB_DLF|TB_DDN));
 fresh(); const uint8_t bits[]={128,32,64,16,8}; const uint8_t modes[]={MODE_SW_PRO,MODE_DS4_GAME,MODE_XBOX,MODE_GAMECUBE,MODE_PS3};
 static_assert(sizeof bits == sizeof modes);
 for (unsigned i=0;i<sizeof bits;i++) { r[9]=0x50; r[8]=bits[i]; run(); assert(req==modes[i] && in.buttons==0); run(); assert(req==0); r[9]=0; r[8]=0; run(); }
#ifdef PORT_PS4_LOG
 fresh(); r[9]=0x80; run(); assert(req==0 && in.buttons==TB_L4);
 // Start timing only when the full chord first appears. Never forward it.
 r[9]=0xd0; run(); assert(!req && !in.buttons);
 for(int i=0;i<124;++i) { run(); assert(!req && !in.buttons); }
 run(7999); assert(!req); run(1); assert(req==REQUEST_WEB_PAIRING);
 for(int i=0;i<200;++i) { run(); assert(!req); }
 r[9]=0; run(); r[9]=0xd0; run(); assert(!req);
 // Release any part of the chord cancels the elapsed time.
 for(int i=0;i<100;++i) { run(); assert(!req); }
 r[9]=0x50; run(); r[9]=0xd0; run();
 for(int i=0;i<125;++i) { run(); assert(req==(i==124?REQUEST_WEB_PAIRING:0)); }
 // Dropped/stale stream does not satisfy the hold, nor does a reconnect.
 fresh(); r[9]=0xd0; run(); for(int i=0;i<100;++i) run();
 run(2000000); assert(!req); for(int i=0;i<100;++i) { run(); assert(!req); }
 d.resetPairingHold(); run(); for(int i=0;i<124;++i) { run(); assert(!req); }
 run(); assert(req==REQUEST_WEB_PAIRING);
 fresh(); r[9]=0xd0; r[8]=0x80; run(); assert(req==MODE_SW_PRO); // existing chord wins
#endif
 // RB must remain an ordinary bumper outside the full mode chord.
 fresh(); r[8]=4; run(); assert(req==0 && in.buttons==TB_RB);
 r[9]=0x50; run(); assert(req==0 && in.buttons==TB_RB);
 run(); assert(req==0 && in.buttons==TB_RB);
 r[9]=0x40; run(); assert(req==0 && (in.buttons&TB_RB));
 r[9]=0x10; run(); assert(req==0 && (in.buttons&TB_RB));
 fresh(); r[9]=0x50; r[10]=1; run(); assert(!d.mouse_mode && in.buttons==0); run(); assert(!d.mouse_mode);
 r[9]=0; r[10]=16; run(); assert(!in.rx && !in.ry);
 // Reach full radial output at 93% of nominal pad radius, at every angle.
 for (int degrees=0; degrees<360; degrees+=5) {
  const double a=degrees*3.141592653589793/180.0;
  for (int radius : {13107,30000,30476,32767}) {
   const int16_t x=std::lround(radius*std::cos(a)), y=std::lround(radius*std::sin(a));
   axis(20,x); axis(22,y); run();
   assert(in.rpx==x && in.rpy==y);
   const double expected=std::fmin(radius/0.93,32767.0);
   assert(std::abs(std::hypot(double(in.rx),double(in.ry))-expected)<2.0);
   assert(std::abs(in.rx-expected*std::cos(a))<2.0);
   assert(std::abs(in.ry-expected*std::sin(a))<2.0);
  }
 }
 for (int sign : {-1,1}) {
  axis(20,sign*30474); axis(22,0); run(); assert(in.rx==sign*32767 && !in.ry);
  axis(20,0); axis(22,sign*30474); run(); assert(in.ry==sign*32767 && !in.rx);
 }
 axis(20,-32768); axis(22,-32768); run();
 assert(in.rx==in.ry && in.rx<0 && std::abs(std::hypot(double(in.rx),double(in.ry))-32767)<2);
 r[10]=0; run(); assert(!in.rx && !in.ry);
 r[9]=0x50; r[10]=1; run(); assert(d.mouse_mode && !in.rx && !in.ry);
 // M04-C is a report-domain model. Its initial ramp intentionally
 // differs from the R9 time-normalized immediate-response algorithm.
 auto swipe=[](int sx, int sy, int count=12) {
  fresh(); r[10]=16; run(9000);
  for(int i=1;i<=count;++i) {
   axis(20,i*sx); axis(22,i*sy); run(9000);
   if(i<=2) assert(!in.rx && !in.ry);
  }
 };
#ifndef OPENPUCK_M04C_FALLBACK
 swipe(1000,0);
 assert(in.rx==32767 && std::abs(int(in.ry)+597)<=2 && d.history_count==5);
 r[10]=0; run(5000); assert(d.coast_start_speed>150 && in.rx>0);
 for(int i=0;i<400;++i) run(5000);
 assert(!in.rx && !in.ry && !d.hapticSpeed());
 fresh(); d.filt_dx=100; d.accumulateHaptic(); assert(!d.motionPulse && d.hapticTravel==0);
 d.filt_dx=1000; for(int i=0;i<3;++i) d.accumulateHaptic();
 assert(d.motionPulse && d.hapticTravel==0);
 d.motionPulse=false; d.filt_dx=3100; d.accumulateHaptic();
 assert(d.motionPulse && d.hapticTravel==100);
 swipe(1000,0); d.resetMotion(); assert(!d.kalman.active && !d.motionPulse && !d.hapticTravel);
 run(); assert(!in.rx && !in.ry);
#else
 swipe(1000,0);
 assert(in.rx>30000 && !in.ry && d.history_count==5);
 r[10]=0; run(5000);
 assert(d.coast_start_speed>150 && in.rx>0 && !in.ry);
 const int first=in.rx;
 for(int i=0;i<20;++i) { const int old=in.rx; run(5000); assert(in.rx<=old && in.rx>=0); }
 assert(in.rx<first);
 for(int i=0;i<400;++i) run(5000);
 assert(!in.rx && !in.ry && !d.hapticSpeed() && !d.coast_start_speed);
 // New contact anchors at its own position, discarding the coast.
 swipe(1500,750); r[10]=0; run(); assert(d.coast_start_speed>150);
 r[10]=16; axis(20,-30000); axis(22,20000); run();
 assert(!in.rx && !in.ry && !d.history_count && !d.coast_start_speed);
 // Exact neutral after sustained stationary contact, including at the edge.
 for(int i=0;i<400;++i) run(9000);
 assert(!in.rx && !in.ry);
 r[10]=0; run(); assert(!in.rx && !in.ry);
 // Fine and shallow diagonal output without R9 micro-gate.
 swipe(20,0,20); const int fine=in.rx;
 assert(fine>0 && fine<3800);
 swipe(200,4,20); assert(in.rx>fine && in.ry>0);
 r[10]=0; run(); assert(!in.rx && !in.ry);
 // Symmetric axial output and finite, monotonic coast at different
 // callback intervals (the same elapsed time means the same coast steps).
 int coast_x[3], coast_y[3];
 const uint32_t intervals[]={4000,8000,16000};
 for(unsigned i=0;i<3;++i) {
  swipe(1600,800,16); r[10]=0;
  for(unsigned t=0;t<160000;t+=intervals[i]) run(intervals[i]);
  coast_x[i]=in.rx; coast_y[i]=in.ry;
  assert(in.rx>0 && in.ry>0 && fabsf(d.filt_dx-2*d.filt_dy)<0.001f);
 }
 assert(coast_x[0]==coast_x[1] && coast_x[1]==coast_x[2]);
 assert(coast_y[0]==coast_y[1] && coast_y[1]==coast_y[2]);
 swipe(-1600,-800,16); r[10]=0;
 for(unsigned t=0;t<160000;t+=8000) run(8000);
 assert(in.rx==-coast_x[1] && in.ry==-coast_y[1]);
 // Strong deliberate turns eventually change both axes, including curves.
 swipe(1000,0);
 for(int i=1;i<=12;++i) { axis(20,12000-i*1500); axis(22,i*1500); run(9000); }
 assert(in.rx<0 && in.ry>0);
 // At the filtered edge the stored launch sample is attenuated without
 // suppressing live movement.
 fresh(); r[10]=16; axis(20,29000); axis(22,-8000); run(9000);
 for(int i=1;i<=12;++i) { axis(22,-8000+i*1000); run(9000); }
 assert(in.ry>0 && !in.rx && d.history_count==5);
 assert(d.historical().y==0);
 r[10]=0; run(); assert(!in.ry && !d.coast_start_speed);
 // Report identity, wrap, constant-counter fallback and stale timeout.
 fresh(); r[10]=16;
 for(int i=0;i<=12;++i) { axis(4,int16_t(65528+i)); axis(20,i*1000); run(9000); }
 assert(d.report_counter_active && in.rx>0);
 const int held=in.rx; const auto state=d.state_x;
 r[8]=128; run(4000);
 assert(in.rx==held && d.state_x==state && (in.buttons&TB_A));
 run(28000); assert(!in.rx && !in.ry && !d.history_count);
 axis(4,5); axis(20,-30000); run(8000); assert(!in.rx && !in.ry);
 swipe(1000,0); assert(!d.report_counter_active && in.rx>0);
 axis(20,-30000); run(150000); assert(!in.rx && !in.ry);
 // Mode changes and explicit motion reset clear every filter.
 swipe(1000,0); d.resetMotion(); assert(!d.report_seen && !d.history_count);
 run(); assert(!in.rx && !in.ry);
 swipe(1000,0); r[9]=0x50; r[10]=1; run();
 assert(!d.mouse_mode && !d.history_count && !in.rx && !in.ry);
 r[9]=0; run(); r[9]=0x50; run(); assert(d.mouse_mode && !in.rx && !in.ry);
 #endif
 // Extreme signed-coordinate changes are bounded and finite.
 fresh(); r[10]=16; axis(20,-32768); axis(22,32767); run(9000);
 for(int i=0;i<20;++i) {
  axis(20,i%2? -32768:32767); axis(22,i%2?32767:-32768); run(9000);
  assert(in.rx>=-32767 && in.ry>=-32767 && std::isfinite(d.state_x));
 }
 r[10]=0; for(int i=0;i<400;++i) run(5000);
 assert(!in.rx && !in.ry && !d.hapticSpeed());
 puts("PASS: packet validation, buttons, axes, D-pad, combos, direct joystick, M04-C contact, coast, edge, duplicate and reset");
}

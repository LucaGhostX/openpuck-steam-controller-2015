#include "gamepad_util.h"
#include "steam2015.h"
#include "imu_wire.h"
#include "config.h"
#include "haptics.h"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <initializer_list>
uint8_t g_back[4] = {16,0,0,0};
uint8_t g_qamMap = 0, g_abSwap = 0, g_padHaptics = 0;
uint8_t g_padStick[2] = {PS_OFF,PS_OFF};
PuckInput g_in[NSLOT]{};
unsigned long g_connReplyMs[NSLOT]{};
bool hapticLinkUp(int) {return false;}
bool haptic82Blocked(int) {return false;}
bool relayEnqueue(uint8_t,const uint8_t*,uint8_t,bool,uint8_t,bool) {return false;}
static void check(uint16_t h) {
 const uint32_t dirs=TB_DUP|TB_DDN|TB_DLF|TB_DRT;
 PuckInput in{};
 in.buttons=TB_LPADT|TB_LPADC|TB_DLF|TB_RPADT|TB_RPADC|TB_R3|TB_L3|TB_A;
 in.lpx=-32768;in.lpy=32767;in.lx=1234;in.ly=-5678;in.rx=777;in.ry=-888;
 auto normal=psLeftTouch(in,h);
 assert(!normal.contact && normal.buttons==in.buttons && !(normal.buttons&TB_TOUCH));
 in.buttons|=TB_R4;
 auto p=psLeftTouch(in,h);
 assert(p.contact && p.x==0 && p.y==0 && (p.buttons&TB_TOUCH) && !(p.buttons&dirs));
 assert((p.buttons&(TB_R3|TB_L3|TB_A))==(TB_R3|TB_L3|TB_A));
 assert(in.lx==1234 && in.ly==-5678 && in.rx==777 && in.ry==-888);
 in.buttons&=~TB_LPADC;
 in.lpx=32767;in.lpy=-32768;
 p=psLeftTouch(in,h);assert(p.contact && p.x==1919 && p.y==h-1 && !(p.buttons&TB_TOUCH));
 uint8_t packed[8]{};
 touchPackPadsStateful(0,packed,p.contact,false,p.x,p.y,0,0);
 assert(!(packed[0]&128) && (packed[4]&128));
 assert((packed[1]|((packed[2]&15)<<8))==1919);
 assert(((packed[2]>>4)|(packed[3]<<4))==h-1);
 uint8_t id=packed[0];
 in.buttons&=~TB_R4;
 p=psLeftTouch(in,h);assert(!p.contact && (p.buttons&TB_DLF));
 touchPackPadsStateful(0,packed,p.contact,false,0,0,0,0);
 assert(packed[0]==(id|128) && (packed[4]&128));
 in.buttons|=TB_R4;
 p=psLeftTouch(in,h);
 touchPackPadsStateful(0,packed,p.contact,false,p.x,p.y,0,0);
 assert(packed[0]!=id && !(packed[0]&128));
 in.buttons=TB_R4|TB_RPADT|TB_RPADC|TB_R3;
 p=psLeftTouch(in,h);assert(!p.contact && !(p.buttons&TB_TOUCH) && (p.buttons&TB_R3));
 in.buttons=TB_L4;
 p=psLeftTouch(in,h);assert(!p.contact && (p.buttons&TB_TOUCH));
 // A click bit without physical touch is not a Sony touchpad press.
 in.buttons=TB_R4|TB_LPADC;
 p=psLeftTouch(in,h);assert(!p.contact && !(p.buttons&TB_TOUCH));
 in.buttons|=TB_L3;
 p=psLeftTouch(in,h);assert(!p.contact && !(p.buttons&TB_TOUCH) && (p.buttons&TB_L3));
 // The left grip's independent shortcut still works without touch.
 in.buttons|=TB_L4;
 p=psLeftTouch(in,h);assert(!p.contact && (p.buttons&TB_TOUCH) && (p.buttons&TB_L3));
 // A real pad contact and L3 can coexist without a click.
 in.buttons=TB_R4|TB_LPADT|TB_L3;
 p=psLeftTouch(in,h);assert(p.contact && !(p.buttons&TB_TOUCH) && (p.buttons&TB_L3));
 // Preserve a genuine simultaneous click when the report indicates both.
 in.buttons|=TB_LPADC;
 p=psLeftTouch(in,h);assert(p.contact && (p.buttons&TB_TOUCH) && (p.buttons&TB_L3));
 // Raw SC2015 report with grip + joystick click + overlapping pad click bit.
 Steam2015Decoder decoder{};
 uint8_t raw[64]{}; raw[0]=raw[2]=1; raw[9]=0; raw[10]=0x43;
 uint8_t request=0;
 assert(decoder.decode(raw,sizeof raw,in,request));
 assert(!(in.buttons&TB_LPADC));
 p=psLeftTouch(in,h);assert(!p.contact && !(p.buttons&TB_TOUCH) && (p.buttons&TB_L3));
 assert(psShouldersByte(p.buttons,in.lt,in.rt)&0x40);
 // Raw report with right grip and intentional left pad press, no stick click.
 raw[10]=0x0b;
 assert(decoder.decode(raw,sizeof raw,in,request));
 p=psLeftTouch(in,h);assert(p.contact && (p.buttons&TB_TOUCH) && !(p.buttons&TB_L3));
 // Touch release while grip and stick click remain held.
 raw[10]=0x43;
 assert(decoder.decode(raw,sizeof raw,in,request));
 p=psLeftTouch(in,h);assert(!p.contact && !(p.buttons&TB_TOUCH) && (p.buttons&TB_L3));
 in.buttons=TB_R4;
 p=psLeftTouch(in,h);assert(!p.contact && !(p.buttons&TB_TOUCH));
 // The quick click must not suppress the D-pad or activate a contact.
 in.buttons=TB_L4|TB_LPADT|TB_DLF;
 p=psLeftTouch(in,h);assert(!p.contact && (p.buttons&TB_TOUCH) && (p.buttons&TB_DLF));
 // The existing Start+Select+right-grip chord must not activate Sony touch.
 raw[9]=0x50; raw[10]=0x09;
 assert(decoder.decode(raw,sizeof raw,in,request));
 p=psLeftTouch(in,h);assert(!p.contact && !(p.buttons&TB_TOUCH) && !(in.buttons&TB_R4));
 assert(request==0);
 in={};p=psLeftTouch(in,h);assert(!p.contact && !p.buttons);
 touchPackPadsStateful(0,packed,false,false,0,0,0,0);
}
static void checkGeometry(uint16_t h) {
 PuckInput in{};
 in.buttons=TB_R4|TB_LPADT;
 auto point=[&](int16_t x,int16_t y) {
  in.lpx=x;in.lpy=y;
  auto p=psLeftTouch(in,h);
  assert(p.contact && p.x<=1919 && p.y<h && !(p.buttons&TB_TOUCH));
  return p;
 };
 auto p=point(0,0); assert(p.x==960 && p.y==h/2);
 p=point(-32768,0); assert(p.x==0 && p.y==h/2);
 p=point(32767,0); assert(p.x==1919 && p.y==h/2);
 p=point(0,32767); assert(p.x==960 && p.y==0);
 p=point(0,-32768); assert(p.x==960 && p.y==h-1);
 // Full scale is reached at 86% of nominal physical radius (~28180).
 // The four cardinal edges must be reachable before the physical rim.
 p=point(-28182,0); assert(p.x==0 && p.y==h/2);
 p=point(28182,0); assert(p.x==1919 && p.y==h/2);
 p=point(0,28182); assert(p.x==960 && p.y==0);
 p=point(0,-28182); assert(p.x==960 && p.y==h-1);
 // The new diagonal corner is about 19926 units per axis (previously 23170).
 for (int sx : {-1,1}) for (int sy : {-1,1}) {
  p=point(int16_t(sx*23170),int16_t(sy*23170));
  assert(p.x==(sx<0?0:1919) && p.y==(sy>0?0:h-1));
  p=point(int16_t(sx*19928),int16_t(sy*19928));
  assert(p.x==(sx<0?0:1919) && p.y==(sy>0?0:h-1));
  p=point(int16_t(sx*9963),int16_t(sy*9963));
  assert(std::abs(int(p.x)-(sx<0?480:1439))<=1);
  assert(std::abs(int(p.y)-int(std::lround((h-1)*(sy>0?0.25:0.75))))<=1);
 }
 // Sample rays in every quadrant: movement out from center remains monotonic,
 // and the reduced active radius reaches at least one rectangle edge.
 for(int deg=0;deg<360;++deg) {
  const double a=deg*3.14159265358979323846/180.0;
  int lastX=0,lastY=0;
  for(int step=0;step<=20;++step) {
   const double r=28182.0*step/20;
   p=point(int16_t(std::lround(r*std::cos(a))),int16_t(std::lround(r*std::sin(a))));
   int dx=std::abs(2*int(p.x)-1919),dy=std::abs(2*int(p.y)-(h-1));
   assert(dx>=lastX && dy>=lastY); lastX=dx;lastY=dy;
  }
  assert(p.x<=1 || p.x>=1918 || p.y<=1 || p.y>=h-2);
 }
 // Exhaustively sample a coarse grid, including off-disk points and extremes.
 for(int x=-32768;x<=32767;x+=257) for(int y=-32768;y<=32767;y+=257)
  point(int16_t(x),int16_t(y));
}
static void checkDual(uint16_t h) {
 PuckInput in{};in.buttons=TB_L4|TB_LPADT|TB_RPADT|TB_DLF|TB_R3|TB_L3;
 in.lpx=-32768;in.rpx=32767;in.lpy=32767;in.rpy=-32768;
 auto p=psTouchFrame(in,h);assert(!p.dual&&!p.left&&!p.right&&(p.buttons&TB_TOUCH));
 g_psDualTouch=PS_TOUCH_SHARED;
 p=psTouchFrame(in,h);assert(!p.dual&&!p.left&&!p.right&&(p.buttons&TB_TOUCH));
 in.buttons=(in.buttons & ~TB_L4)|TB_R4;p=psTouchFrame(in,h);
 assert(p.dual&&p.left&&p.right&&p.rightModifier&&!(p.buttons&(TB_TOUCH|TB_DLF|TB_R3))&&(p.buttons&TB_L3));
 assert(p.lx==0&&p.rx==1919&&p.ly==0&&p.ry==h-1);
 uint8_t b[8]{};psPackTouchFrame(0,b,p);assert(!(b[0]&128)&&!(b[4]&128)&&b[0]!=b[4]);
 const auto rid=b[4];in.buttons &= ~TB_LPADT;p=psTouchFrame(in,h);psPackTouchFrame(0,b,p);assert((b[0]&128)&&b[4]==rid);
 in.buttons|=TB_RPADC;p=psTouchFrame(in,h);assert(p.buttons&TB_TOUCH);
 in.buttons|=TB_L4;p=psTouchFrame(in,h);assert(p.buttons&TB_TOUCH);
 in.buttons=TB_LPADT|TB_RPADT|TB_DLF;p=psTouchFrame(in,h);psPackTouchFrame(0,b,p);assert(!p.dual&&(p.buttons&TB_DLF)&&(b[0]&128)&&(b[4]&128));
 g_psDualTouch=PS_TOUCH_SEPARATE;
 const uint32_t pads=TB_LPADT|TB_RPADT|TB_DLF|TB_R3|TB_L3;
 in.buttons=pads|TB_L4;p=psTouchFrame(in,h);assert(p.left&&!p.right&&!p.rightModifier&&!(p.buttons&(TB_DLF|TB_TOUCH))&&(p.buttons&TB_R3));
 in.buttons=pads|TB_R4;p=psTouchFrame(in,h);assert(!p.left&&p.right&&p.rightModifier&&(p.buttons&TB_DLF)&&!(p.buttons&(TB_R3|TB_TOUCH)));
 in.buttons=pads|TB_L4|TB_R4;p=psTouchFrame(in,h);assert(p.left&&p.right&&!(p.buttons&(TB_DLF|TB_R3|TB_TOUCH)));
 psPackTouchFrame(0,b,p);const auto lid=b[0];assert(!(lid&128)&&!(b[4]&128));
 in.buttons=pads|TB_L4|TB_LPADC;p=psTouchFrame(in,h);psPackTouchFrame(0,b,p);assert(b[0]==lid&&(b[4]&128)&&(p.buttons&TB_TOUCH));
 in.buttons=pads|TB_R4|TB_RPADC;p=psTouchFrame(in,h);assert(p.buttons&TB_TOUCH);
 in.buttons=TB_L4|TB_R4|TB_RPADC;p=psTouchFrame(in,h);assert(!(p.buttons&TB_TOUCH));
 in.buttons=pads;p=psTouchFrame(in,h);psPackTouchFrame(0,b,p);assert(!p.dual&&(p.buttons&TB_DLF)&&(p.buttons&TB_R3)&&(b[0]&128)&&(b[4]&128));
 g_psDualTouch=PS_TOUCH_CROSSED;
 in.buttons=pads|TB_R4;p=psTouchFrame(in,h);assert(p.left&&!p.right&&!p.rightModifier&&!(p.buttons&(TB_DLF|TB_TOUCH))&&(p.buttons&TB_R3));
 in.buttons=pads|TB_L4;p=psTouchFrame(in,h);assert(!p.left&&p.right&&p.rightModifier&&(p.buttons&TB_DLF)&&!(p.buttons&(TB_R3|TB_TOUCH)));
 in.buttons=pads|TB_L4|TB_R4;p=psTouchFrame(in,h);assert(p.left&&p.right&&!(p.buttons&(TB_DLF|TB_R3|TB_TOUCH)));
 psPackTouchFrame(0,b,p);const auto crossedRightId=b[4];assert(!(b[0]&128)&&!(crossedRightId&128));
 in.buttons=pads|TB_L4|TB_RPADC;p=psTouchFrame(in,h);psPackTouchFrame(0,b,p);assert((b[0]&128)&&b[4]==crossedRightId&&(p.buttons&TB_TOUCH));
 in.buttons=pads|TB_R4|TB_LPADC;p=psTouchFrame(in,h);assert(p.left&&!p.right&&(p.buttons&TB_TOUCH));
 in.buttons=pads;p=psTouchFrame(in,h);psPackTouchFrame(0,b,p);assert(!p.dual&&(p.buttons&TB_DLF)&&(p.buttons&TB_R3)&&(b[0]&128)&&(b[4]&128));
 g_psDualTouch=PS_TOUCH_SINGLE;
 for (uint8_t mode : {PS_TOUCH_SHARED, PS_TOUCH_SEPARATE, PS_TOUCH_CROSSED}) {
  Steam2015Decoder d{};uint8_t raw[64]{};raw[0]=raw[2]=1;raw[10]=17;raw[20]=127;
  if(mode==PS_TOUCH_CROSSED) {raw[10]=16;raw[9]=128;}
  uint8_t req=0;d.acc_x=12000;d.prev_touch=true;assert(d.decode(raw,64,in,req,8000,mode));assert(!in.rx&&!in.ry&&!d.prev_touch&&!d.acc_x);
  raw[10]=mode==PS_TOUCH_CROSSED?17:16;raw[9]=mode==PS_TOUCH_CROSSED?0:128;assert(d.decode(raw,64,in,req,8000,mode));assert(!in.rx&&!in.ry);
  d.mouse_mode=false;assert(d.decode(raw,64,in,req,8000,mode));assert(in.rx!=0);
 }
}
int main(){
 // Motion conversions and calibration must not alter touch fields.
 PuckInput motion{};
 motion.ax=-16384; motion.ay=8192; motion.az=16384;
 motion.gx=16384; motion.gy=-8192; motion.gz=32767;
 auto frame=psImuFromSteam(motion);
 assert(frame.ax==-8192 && frame.ay==8192 && frame.az==-4096);
 assert(frame.gx==16000 && frame.gy==31999 && frame.gz==8000);
 uint8_t cal[40]{}; psNeutralCalib(cal);
 auto le=[&](int i){return int16_t(uint16_t(cal[i]) | (uint16_t(cal[i+1])<<8));};
 for (int i=6; i<18; i+=4) {assert(le(i)==16000 && le(i+2)==-16000);}
 assert(le(18)==1000 && le(20)==1000);
 for (int i=22; i<34; i+=4) {assert(le(i)==8192 && le(i+2)==-8192);}
 assert(ds4SensorTicks(8000)==1500 && ds4SensorTicks(1048576)==0);
 assert(ds4SensorTicks(0xffffffffu)==65535);
 assert(switchAccel(16384)==4096 && switchGyro(16384)==14287);
 uint8_t sixaxis[8]{};
 auto be=[&](int i){return uint16_t(uint16_t(sixaxis[i])<<8 | sixaxis[i+1]);};
 ds3Motion(sixaxis,PuckInput{}); for (int i=0;i<8;i+=2) assert(be(i)==512);
 ds3Motion(sixaxis,motion);
 assert(be(0)==399 && be(2)==569 && be(4)==399 && be(6)==0);
 // Six static poses for the DS3 wire mapping.
 struct Pose { int16_t ax,ay,az; uint16_t x,y,z; };
 const Pose poses[] = {
  {0,-16384,0,512,399,512}, // face up
  {0,16384,0,512,625,512}, // face down
  {0,0,-16384,512,512,625}, // triggers up
  {0,0,16384,512,512,399}, // triggers down
  {-16384,0,0,399,512,512}, // left grip down
  {16384,0,0,625,512,512}, // right grip down
 };
 for (const auto &pose:poses) {
  PuckInput sample{}; sample.ax=pose.ax; sample.ay=pose.ay; sample.az=pose.az;
  ds3Motion(sixaxis,sample);
  assert(be(0)==pose.x && be(2)==pose.y && be(4)==pose.z && be(6)==512);
 }
 PuckInput extreme{}; extreme.ax=INT16_MIN;
 ds3Motion(sixaxis,extreme); assert(be(0)==286);
 motion.gz=INT16_MIN; ds3Motion(sixaxis,motion); assert(be(6)==1023);
 motion.gz=-1475; ds3Motion(sixaxis,motion); assert(be(6)==635);
 check(942);check(1080);checkDual(942);checkDual(1080);checkGeometry(942);checkGeometry(1080);
 puts("DS4/DualSense touch, sensor units/calibration/timestamps and Sixaxis encoding tests passed");
}

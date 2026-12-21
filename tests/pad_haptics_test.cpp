#include "pad_haptics.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
using namespace pad_haptics;
int main()
{
 const auto both=TB_LPADT|TB_RPADT;
 for (uint8_t mode : {MODE_XBOX, MODE_SW_PRO, MODE_GAMECUBE, MODE_PS3}) {
  auto r=roles(mode,PS_TOUCH_SHARED,true,both|TB_R4,false);
  assert(r.left==Role::Idle && r.right==Role::Relative);
 }
 for (uint8_t mode : {MODE_DS4_GAME, MODE_PS5_GAME}) {
  auto r=roles(mode,PS_TOUCH_SINGLE,true,both|TB_R4,false);
  assert(r.left==Role::Touch && r.right==Role::Relative);
  r=roles(mode,PS_TOUCH_SHARED,true,both|TB_R4,false);
  assert(r.left==Role::Touch && r.right==Role::Touch);
  r=roles(mode,PS_TOUCH_CROSSED,true,both|TB_R4,false);
  assert(r.left==Role::Touch && r.right==Role::Relative);
  r=roles(mode,PS_TOUCH_CROSSED,true,both|TB_L4,false);
  assert(r.left==Role::Idle && r.right==Role::Touch);
  r=roles(mode,PS_TOUCH_SEPARATE,false,both|TB_L4,false);
  assert(r.left==Role::Touch && r.right==Role::Direct);
 }
 assert(roles(0,0,true,both,true).right==Role::Idle);
 assert(roles(MODE_XBOX,0,true,0,true).right==Role::Inertia);
 assert(roles(MODE_XBOX,0,false,0,true).right==Role::Idle);
 assert(roles(MODE_DS4_GAME,PS_TOUCH_SHARED,true,TB_R4,true).right==Role::Idle);
 assert(roles(MODE_XBOX,0,false,TB_RPADC,false).right==Role::Idle);
 Engine e; PuckInput in{}; Roles touch{Role::Touch,Role::Touch};
 e.sample(in,touch,0,0,8000); assert(e.ready(0)==-1);
 for (unsigned i=1;i<=100;++i) {
  in.lpx=i%2?40:0; in.rpx=in.lpx;
  e.sample(in,touch,0,i,8000); assert(e.ready(i)==-1);
 }
 in.lpx=in.rpx=2000;e.sample(in,touch,0,101,8000);
 assert(e.ready(101)==0);e.consumed(0,101);
 assert(e.ready(108)==-1&&e.ready(109)==1);e.consumed(1,109);
 assert(e.ready(140)==-1);
 assert(e.setting[0]==5 && e.setting[1]==5);
 uint8_t bytes[64];e.packet(0,bytes);
 assert(bytes[0]==0x8f&&bytes[1]==8&&bytes[2]==1&&bytes[3]==200&&bytes[4]==0&&bytes[7]==1&&bytes[8]==0&&bytes[9]==uint8_t(-9));
 e.setting[0]=6;e.packet(0,bytes);assert(bytes[3]==69&&bytes[4]==1&&bytes[9]==uint8_t(-6));
 e.setting[1]=7;e.packet(1,bytes);assert(bytes[2]==0&&bytes[3]==244&&bytes[4]==1&&bytes[9]==uint8_t(-3));
 e.setting[0]=2;in.lpx=10000;in.rpx=10000;e.sample(in,touch,0,150,8000);
 assert(e.ready(150)==1);assert(e.ready(174)==-1); // expired
 e.sample(in,{Role::Idle,Role::Direct},0,175,8000);assert(e.ready(175)==-1);
 in.rpx+=2000;e.sample(in,{Role::Idle,Role::Direct},0,180,8000);assert(e.ready(180)==1);
 e.sample(in,{Role::Idle,Role::Idle},0,181,8000);assert(e.ready(181)==-1);
 e.sample(in,{Role::Idle,Role::Inertia},16000,190,8000);assert(e.ready(190)==-1);
 e.sample(in,{Role::Idle,Role::Inertia},16000,198,8000);assert(e.ready(198)==1);
 e.sample(in,{Role::Idle,Role::Inertia},16000,400,202000);assert(e.ready(400)==-1);
 assert(validSetting(1)&&validSetting(7)&&!validSetting(0)&&!validSetting(4)&&!validSetting(8));
 // Each of the eight masks must gate actual motion independently of pad enable.
 for(uint8_t mask=0;mask<=allModes;++mask) {
  for(Role role : {Role::Idle,Role::Direct,Role::Relative,Role::Touch,Role::Inertia}) {
   const uint8_t bit=role==Role::Direct?2:role==Role::Touch?4:
                    (role==Role::Relative||role==Role::Inertia)?1:0;
   Engine a; a.modes=mask; PuckInput p{};
   a.sample(p,{Role::Idle,role},0,0,8000);
   p.rpx=2000; a.sample(p,{Role::Idle,role},32000,20,8000);
   assert(a.ready(20)==((mask&bit)?1:-1));
   a.modes=0; a.sample(p,{Role::Idle,role},32000,21,8000);
   assert(a.ready(21)==-1);
  }
  Engine b;b.modes=mask;PuckInput p{};
  b.sample(p,touch,0,0,8000);p.lpx=p.rpx=2000;b.sample(p,touch,0,20,8000);
  assert(b.ready(20)==((mask&touchMode)?0:-1));
  if(mask&touchMode){b.consumed(0,20);assert(b.ready(28)==1);}
 }
 // Direction-independent distance, including the full signed pad span.
 assert(distance(1000,0)==1000&&distance(600,800)==1000);
 assert(distance(-65535,65535)==92680);
 // Each role has a distinct spatial profile; touch/direct are softer.
 for(Role role : {Role::Relative,Role::Direct,Role::Touch}) {
  Engine a; PuckInput p{};
  a.sample(p,{Role::Idle,role},0,0,8000);
  p.rpx=1000;a.sample(p,{Role::Idle,role},0,8,8000);
  assert(a.ready(8)==(role==Role::Relative?1:-1));
  p.rpx=1500;a.sample(p,{Role::Idle,role},0,16,8000);
  assert(a.ready(16)==1);a.packet(1,bytes);
  assert(bytes[9]==uint8_t(-6+profile(role).gainOffset));
 }
 // Interleaving does not change the rate ceiling of an individual pad.
 Engine rate; PuckInput p{};rate.sample(p,touch,0,0,8000);
 p.lpx=p.rpx=2000;rate.sample(p,touch,0,8,8000);
 assert(rate.ready(8)==0);rate.consumed(0,8);
 p.lpx=4000;rate.sample(p,touch,0,16,8000);
 assert(rate.ready(16)==1);rate.consumed(1,16);
 assert(rate.ready(23)==-1&&rate.ready(24)==0);rate.consumed(0,24);
 // At release, preserve fractional phase but not a stale queued touch tick.
 Pad ball;ball.sample(Role::Relative,0,0,1600,0,8000);
 ball.sample(Role::Relative,800,0,1600,8,8000);
 assert(ball.travel==800&&!ball.pending);
 ball.sample(Role::Inertia,0,0,1600,16,8000);
 assert(ball.pending&&ball.travel==50);
 ball.sample(Role::Idle,0,0,0,24,8000);
 assert(!ball.pending&&ball.travel==0);
 // Same integrated travel at different sampling rates, including fractions.
 Pad a,b;a.sample(Role::Inertia,0,0,1001,0,8000);
 b.sample(Role::Inertia,0,0,1001,0,8000);
 a.sample(Role::Inertia,0,0,1001,32,32000);
 for(unsigned t=8;t<=32;t+=8)b.sample(Role::Inertia,0,0,1001,t,8000);
 assert(a.travel==b.travel&&a.inertiaRemainder==b.inertiaRemainder);
 // A long gap drops phase and pending effects.
 b.sample(Role::Inertia,0,0,32768,200,168000);
 assert(!b.pending&&b.travel==0&&b.inertiaRemainder==0);
 puts("pad_haptics: roles, motion, idle, fairness, finite pulse, expiry, settings PASS");
}

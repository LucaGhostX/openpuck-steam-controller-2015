#pragma once
#include <math.h>

// Independent constant-velocity estimator; two uncoupled covariance blocks.
struct MotionKalman {
 struct Axis {
  float p=0, v=0, a=0, c=0, e=0, d=0, last=0;
 } axis[2];
 bool active=false;
 float blend=0;
 void reset() { *this = MotionKalman{}; }
 void update(float x, float y, float &ox, float &oy) {
  constexpr float cs=.965925826f, sn=.258819045f, dt=.005f;
  float z[2]={truncf(x*cs-y*sn)+1000, truncf(x*sn+y*cs)+1000};
  for (auto &n:z) n=fmaxf(-32768,fminf(32767,n));
  const float r=fminf(1,sqrtf(z[0]*z[0]+z[1]*z[1])/32768);
  const float speed=sqrtf(axis[0].v*axis[0].v+axis[1].v*axis[1].v);
  blend=.8f*blend+.2f*fmaxf(0,fminf(1,(speed-150)/975));
  const float q=50+8700*blend;
  constexpr float central[2]={24773.267578125f,27026.0859375f};
  constexpr float outer[2]={38403.52734375f,60866.87109375f};
  for (unsigned i=0;i<2;++i) {
   auto &s=axis[i];
   const float rp=central[i]+(outer[i]-central[i])*r, rv=2*rp;
   if (!active) { s={z[i],0,rp,0,0,rv,z[i]}; continue; }
   const float delta=z[i]-s.last; s.last=z[i]; s.p+=dt*s.v;
   s.a=(s.a+dt*s.e)+(s.c+dt*s.d)*dt+q;
   s.c+=dt*s.d; s.e+=dt*s.d; s.d+=2*q;
   const float aa=s.a+rp, dd=s.d+rv, det=aa*dd-s.c*s.e;
   const float k00=(s.a*dd-s.c*s.e)/det, k01=s.c*rp/det;
   const float k10=s.e*rv/det, k11=(s.d*aa-s.e*s.c)/det;
   const float ip=z[i]-s.p, iv=delta-s.v;
   s.p+=k00*ip+k01*iv; s.v+=k10*ip+k11*iv;
   const float a=(1-k00)*s.a-k01*s.e, c=(1-k00)*s.c-k01*s.d;
   const float e=-k10*s.a+(1-k11)*s.e, d=-k10*s.c+(1-k11)*s.d;
   s.a=a; s.c=c; s.e=e; s.d=d;
  }
  active=true;
  const float px=truncf(axis[0].p), py=truncf(axis[1].p);
  ox=px*cs+py*sn; oy=-px*sn+py*cs;
 }
};

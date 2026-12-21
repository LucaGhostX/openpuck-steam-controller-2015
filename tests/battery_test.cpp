#include "battery.h"
#include <cassert>
#include <cstdio>
int main()
{
 for (unsigned i=0; i<=255; ++i) {
  const uint8_t p = i;
  assert(battery::capacity(p) == (i <= 100 ? i : 100));
  assert(battery::ds4(p) == (i <= 100 ? i/10 : 0x1b));
  assert(battery::ds3(p) == (i<13?1:i<38?2:i<63?3:i<88?4:5));
  assert(battery::switchPro(p) == (i<10?0:i<30?32:i<50?64:i<70?96:128));
 }
 uint8_t data[64]={1,0,4,11}, pct=255;
 assert(battery::decode(data,64,pct) && pct==0);
 data[14]=100;
 assert(battery::decode(data,64,pct) && pct==100);
 for (unsigned n=0;n<64;++n) assert(!battery::decode(data,n,pct));
 data[14]=101; assert(!battery::decode(data,64,pct) && pct==100);
 assert(!battery::decode(nullptr,64,pct));
 data[14]=42; data[1]=1; assert(!battery::decode(data,64,pct));
 puts("battery: source validation, fallback and wire capacities PASS");
}

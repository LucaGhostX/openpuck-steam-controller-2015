#include <cassert>
#include <array>
#include <cstdio>
#include "ps4_log_wire.h"
#include "ps4_credentials.h"
int main() {
 for(unsigned m=0;m<256;++m) {
  bool expected=m==1||m==2||m==4||m==8||m==9||m==10||m==11||m==12||m==14;
  assert(pslog::validMode(static_cast<uint8_t>(m))==expected);
 }
 assert(pslog::modeMask==0x5f16 && pslog::legacyModeMask==0x5f96);
 for(unsigned n=0;n<=513;++n) {
  pslog::Header h{0x31474c50,1,n,0};
  size_t size=16+16*n;
  assert(pslog::validHeader(h,size)==(n<=512));
  assert(!pslog::validHeader(h,size-1)); assert(!pslog::validHeader(h,size+1));
  h.sequence=0; assert(!pslog::validHeader(h,size));
 }
 uint8_t bytes[4]; pslog::write32(bytes,0x89abcdef);
 assert(bytes[0]==0xef&&bytes[1]==0xcd&&bytes[2]==0xab&&bytes[3]==0x89);
 assert(pslog::read32(bytes)==0x89abcdef);
 uint32_t seq[3]={5,2,9}; assert(pslog::targetSlot(seq)==1&&pslog::nextSequence(seq)==10);
 seq[2]=0; assert(pslog::targetSlot(seq)==2); seq[0]=UINT32_MAX; assert(pslog::nextSequence(seq)==0);
 for(size_t key: {ps4cred::minKey,ps4cred::maxKey}) {
  std::array<uint8_t,ps4cred::maxSize> b{}; size_t n=ps4cred::prefix+key+4;
  pslog::write32(b.data(),ps4cred::magic); pslog::write32(b.data()+4,key);
  auto d=b.data()+ps4cred::prefix; d[0]=0x30; d[1]=0x82; d[2]=(key-4)>>8; d[3]=(key-4)&255;
  pslog::write32(b.data()+n-4,ps4cred::crc32(b.data(),n-4));
  assert(ps4cred::valid(b.data(),n)); assert(!ps4cred::valid(b.data(),n-1));
  for(size_t i=0;i<n;++i) { b[i]^=1; assert(!ps4cred::valid(b.data(),n)); b[i]^=1; }
 }
 puts("Final contracts: mode IDs, log boundaries, LE bytes, slots, synthetic credential corruption passed");
}

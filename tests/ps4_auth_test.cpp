#include "ps4_auth_protocol.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace ps4auth;
static void page(uint8_t *p,uint8_t id,uint8_t index) {
 memset(p,0,63); p[0]=id; p[1]=index;
 for(unsigned i=0;i<56;i++) p[3+i]=uint8_t(index*56+i);
 writeCrc(0xf0,p,59);
}
int main() {
 Session s; uint8_t p[64]{}; Job job{};
 assert(!s.get(0xf1,p,63)); assert(!s.get(0xf3,p,6));
 assert(s.get(0xf3,p,7)==7&&p[1]==56&&p[2]==56);
 assert(s.get(0xf2,p,15)==15&&p[1]==16);
 page(p,7,1); assert(!s.set(p,63));
 page(p,7,0); assert(!s.set(p,62));p[10]^=1; assert(!s.set(p,63));
 page(p,7,0);assert(s.set(p,63));
 page(p,7,2);assert(!s.set(p,63));page(p,8,1);assert(!s.set(p,63));
 for(uint8_t i=1;i<5;i++){page(p,7,i);assert(s.set(p,63));}
 assert(s.state()==State::Pending&&s.take(job)&&!s.take(job));
 for(unsigned i=0;i<256;i++)assert(job.nonce[i]==uint8_t(i));
 assert(s.get(0xf2,p,15)==15&&p[1]==16&&!s.get(0xf1,p,63));
 uint8_t response[responseSize];for(unsigned i=0;i<sizeof response;i++)response[i]=uint8_t(i*3);
 s.complete(job.generation,response);assert(s.state()==State::Ready);
 assert(s.get(0xf2,p,15)==15&&p[0]==7&&!p[1]&&reportCrc(0xf2,p,11)==ps4cred::le32(p+11));
 assert(!s.get(0xf1,p,62));
 for(unsigned i=0;i<pageCount;i++) {
  assert(s.get(0xf1,p,63)==63&&p[0]==7&&p[1]==i&&p[2]==0);
  assert(!memcmp(p+3,response+i*pageSize,pageSize));assert(reportCrc(0xf1,p,59)==ps4cred::le32(p+59));
 }
 assert(s.state()==State::Sent&&!s.get(0xf1,p,63));
 for(uint8_t i=0;i<5;i++){page(p,8,i);assert(s.set(p,63));}assert(s.take(job));
 s.get(0xf3,p,7);s.complete(job.generation,response);assert(s.state()==State::Idle);
 for(uint8_t i=0;i<5;i++){page(p,9,i);assert(s.set(p,63));}assert(s.take(job));s.complete(job.generation,nullptr);assert(s.state()==State::Failed&&!s.get(0xf1,p,63));
 // Synthetic public fields exercise DER bounds without storing any key.
 std::vector<uint8_t> inner={2,1,0,2,0x82,1,1,0};inner.resize(inner.size()+256,0xff);inner.insert(inner.end(),{2,3,1,0,1});
 auto wrap=[](uint8_t tag,const std::vector<uint8_t>&v){std::vector<uint8_t> out={tag,0x82,uint8_t(v.size()>>8),uint8_t(v.size())};out.insert(out.end(),v.begin(),v.end());return out;};
 auto seq=wrap(0x30,inner);auto oct=wrap(4,seq);std::vector<uint8_t> outer={2,1,0,0x30,0};outer.insert(outer.end(),oct.begin(),oct.end());auto der=wrap(0x30,outer);
 Span modulus{},exponent{};assert(publicParts(der.data(),der.size(),modulus,exponent));assert(modulus.n==256&&exponent.n==3&&exponent.p[2]==1);
 for(size_t n=0;n<der.size();n++)assert(!publicParts(der.data(),n,modulus,exponent));
 der.back()=2;assert(!publicParts(der.data(),der.size(),modulus,exponent));
 // The new Mbed TLS backend requires a complete PKCS#8 RSA structure.
 // These integers are deliberately synthetic, not a mathematically valid key.
 auto tlv=[](uint8_t tag,const std::vector<uint8_t>&v){
  std::vector<uint8_t> out{tag};
  if(v.size()<128) out.push_back(uint8_t(v.size()));
  else if(v.size()<256) {out.push_back(0x81);out.push_back(uint8_t(v.size()));}
  else {out.push_back(0x82);out.push_back(uint8_t(v.size()>>8));out.push_back(uint8_t(v.size()));}
  out.insert(out.end(),v.begin(),v.end());return out;
 };
 auto append=[](std::vector<uint8_t>&out,const std::vector<uint8_t>&v){out.insert(out.end(),v.begin(),v.end());};
 auto positive=[&](size_t n,uint8_t v){std::vector<uint8_t> b(n,v);if(v&128)b.insert(b.begin(),0);return tlv(2,b);};
 std::vector<uint8_t> priv={2,1,0};
 append(priv,positive(256,0xff));append(priv,tlv(2,{1,0,1}));
 append(priv,positive(256,0x33));
 for(unsigned i=0;i<5;i++)append(priv,positive(128,0x7f));
 std::vector<uint8_t> privOuter={2,1,0};
 append(privOuter,tlv(0x30,{0x06,0x09,0x2a,0x86,0x48,0x86,0xf7,0x0d,1,1,1,5,0}));
 append(privOuter,tlv(4,tlv(0x30,priv)));
 auto privateDer=tlv(0x30,privOuter);
 PrivateParts parts{};
 assert(privateParts(privateDer.data(),privateDer.size(),parts));
 assert(parts.n.n==256&&parts.e.n==3&&parts.p.n==128&&parts.q.n==128);
 for(size_t n=0;n<privateDer.size();n++)assert(!privateParts(privateDer.data(),n,parts));
 auto wrong=privateDer;wrong[15]^=1;assert(!privateParts(wrong.data(),wrong.size(),parts));
 wrong=privateDer;wrong.push_back(0);assert(!privateParts(wrong.data(),wrong.size(),parts));
 assert(!privateParts(der.data(),der.size(),parts));
 puts("PS4 auth protocol: ordered pages, CRC, bounds, stale jobs, no fabricated success, DER bounds passed (synthetic data)");
}

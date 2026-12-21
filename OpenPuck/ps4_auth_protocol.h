#pragma once
#include "ps4_credentials.h"
#include <string.h>

// Independently implemented framing, based on GP2040-CE v0.7.12
// PS4Driver.cpp and PS4Auth.cpp (MIT; see NOTICE.md). No credentials here.
namespace ps4auth {
constexpr size_t nonceSize=256, pageSize=56, responseSize=1064;
constexpr uint8_t pageCount=responseSize/pageSize;
static_assert(pageCount*pageSize==responseSize,"authentication page size");
enum class State : uint8_t { Idle, Collecting, Pending, Signing, Ready, Sent, Failed };
struct Job { uint32_t generation; uint8_t nonce[nonceSize]; };
inline uint32_t reportCrc(uint8_t id,const uint8_t *p,size_t n) {
 uint8_t wire[64];
 if(n>63) return 0;
 wire[0]=id; memcpy(wire+1,p,n);
 return ps4cred::crc32(wire,n+1);
}
inline void writeCrc(uint8_t id,uint8_t *p,size_t n) {
 const uint32_t crc=reportCrc(id,p,n);
 for(unsigned i=0;i<4;i++) p[n+i]=uint8_t(crc>>(8*i));
}
// All calls belong to core 0; the worker uses a separate mailbox.
class Session {
 State state_=State::Idle;
 uint32_t generation_=0;
 uint8_t nonceId_=0,nextIn_=0,nextOut_=0;
 uint8_t nonce_[nonceSize]{},reply_[responseSize]{};
public:
 State state() const { return state_; }
 uint32_t generation() const { return generation_; }
 void reset() {
  ++generation_; state_=State::Idle; nonceId_=nextIn_=nextOut_=0;
  ps4cred::wipe(nonce_,sizeof nonce_); ps4cred::wipe(reply_,sizeof reply_);
 }
 bool set(const uint8_t *p,size_t n) {
  if(!p||n!=63||p[1]>4||p[2]!=0||reportCrc(0xf0,p,59)!=ps4cred::le32(p+59)) return false;
  const uint8_t id=p[0],page=p[1];
  if(page==0) { reset(); nonceId_=id; state_=State::Collecting; }
  if(state_!=State::Collecting||id!=nonceId_||page!=nextIn_) return false;
  memcpy(nonce_+page*pageSize,p+3,page==4?32:pageSize);
  ++nextIn_;
  if(nextIn_==5) state_=State::Pending;
  return true;
 }
 bool take(Job &job) {
  if(state_!=State::Pending) return false;
  job.generation=generation_; memcpy(job.nonce,nonce_,sizeof nonce_);
  ps4cred::wipe(nonce_,sizeof nonce_); state_=State::Signing; return true;
 }
 void complete(uint32_t generation,const uint8_t *result) {
  if(state_!=State::Signing||generation!=generation_) return;
  if(!result) { state_=State::Failed; return; }
  memcpy(reply_,result,sizeof reply_); nextOut_=0; state_=State::Ready;
 }
 uint16_t get(uint8_t rid,uint8_t *p,size_t n) {
  if(!p) return 0;
  if(rid==0xf3 && n>=7) {
   reset(); memset(p,0,7); p[1]=p[2]=pageSize; return 7;
  }
  if(rid==0xf2 && n>=15) {
   memset(p,0,15); p[0]=nonceId_; p[1]=state_==State::Ready?0:16;
   writeCrc(rid,p,11); return 15;
  }
  if(rid==0xf1 && n>=63 && state_==State::Ready && nextOut_<pageCount) {
   p[0]=nonceId_; p[1]=nextOut_; p[2]=0;
   memcpy(p+3,reply_+nextOut_*pageSize,pageSize); writeCrc(rid,p,59);
   if(++nextOut_==pageCount) { state_=State::Sent; ps4cred::wipe(reply_,sizeof reply_); }
   return 63;
  }
  return 0;
 }
};
// Extract bounded components from normalized PKCS#8 DER.
struct Span { const uint8_t *p; size_t n; };
inline bool readTlv(Span &in,uint8_t tag,Span &out) {
 if(in.n<2||in.p[0]!=tag) return false;
 size_t pos=2,len=in.p[1];
 if(len&128) {
  const size_t count=len&127; if(!count||count>2||in.n<pos+count||!in.p[pos]) return false;
  len=0; for(size_t i=0;i<count;i++) len=(len<<8)|in.p[pos++];
  if(len<128) return false;
 }
 if(len>in.n-pos) return false;
 out={in.p+pos,len}; in.p+=pos+len; in.n-=pos+len; return true;
}
inline bool integer(Span &in,Span &value) {
 if(!readTlv(in,2,value)||!value.n||(value.p[0]&128)) return false;
 if(value.n>1&&value.p[0]==0) { ++value.p; --value.n; if(!(value.p[0]&128)) return false; }
 return true;
}
inline bool publicParts(const uint8_t *der,size_t n,Span &modulus,Span &exponent) {
 Span in{der,n},outer{},version{},alg{},oct{},inner{};
 if(!der||!readTlv(in,0x30,outer)||in.n||!integer(outer,version)||version.n!=1||version.p[0]!=0||
    !readTlv(outer,0x30,alg)||!readTlv(outer,4,oct)||outer.n||
    !readTlv(oct,0x30,inner)||oct.n||!integer(inner,version)||version.n!=1||version.p[0]!=0||
    !integer(inner,modulus)||!integer(inner,exponent)) return false;
 if(modulus.n!=256||!(modulus.p[0]&128)||!(modulus.p[255]&1)||!exponent.n||exponent.n>4||!(exponent.p[exponent.n-1]&1)) return false;
 uint32_t e=0; for(size_t i=0;i<exponent.n;i++) e=(e<<8)|exponent.p[i];
 return e>=3;
}
struct PrivateParts { Span n, e, p, q; };
inline bool privateParts(const uint8_t *der, size_t n, PrivateParts &out) {
 Span in{der,n},outer{},version{},alg{},oct{},inner{},d{},dp{},dq{},qi{};
 // rsaEncryption OID followed by NULL, as exported by WebCrypto.
 constexpr uint8_t rsaAlg[]={0x06,0x09,0x2a,0x86,0x48,0x86,0xf7,0x0d,0x01,0x01,0x01,0x05,0};
 if(!der||!readTlv(in,0x30,outer)||in.n||!integer(outer,version)||version.n!=1||version.p[0]!=0||
    !readTlv(outer,0x30,alg)||alg.n!=sizeof rsaAlg||memcmp(alg.p,rsaAlg,sizeof rsaAlg)||
    !readTlv(outer,4,oct)||outer.n||!readTlv(oct,0x30,inner)||oct.n||
    !integer(inner,version)||version.n!=1||version.p[0]!=0||
    !integer(inner,out.n)||!integer(inner,out.e)||!integer(inner,d)||
    !integer(inner,out.p)||!integer(inner,out.q)||!integer(inner,dp)||
    !integer(inner,dq)||!integer(inner,qi)||inner.n) return false;
 if(out.n.n!=256||!(out.n.p[0]&128)||!(out.n.p[255]&1)||
    out.e.n>4||!(out.e.p[out.e.n-1]&1)||out.p.n<120||out.p.n>128||
    out.q.n<120||out.q.n>128||!(out.p.p[out.p.n-1]&1)||!(out.q.p[out.q.n-1]&1)||
    d.n>256||dp.n>128||dq.n>128||qi.n>128) return false;
 uint32_t e=0; for(size_t i=0;i<out.e.n;i++) e=(e<<8)|out.e.p[i];
 return e>=3;
}

}

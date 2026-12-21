#pragma once
#include <stddef.h>
#include <stdint.h>

namespace ps4cred {
// OPC1, LE32 DER length, 16 serial bytes, 256 signature bytes, PKCS#8 DER,
// LE32 CRC-32 of preceding bytes. CRC detects corruption, not authenticity.
constexpr uint32_t magic = 0x3143504f;
constexpr size_t prefix = 280, maxKey = 2048, minKey = 512;
constexpr size_t minSize = prefix + minKey + 4, maxSize = prefix + maxKey + 4;
constexpr size_t chunk = 51;
inline uint32_t le32(const uint8_t *p) {
 return uint32_t(p[0]) | uint32_t(p[1]) << 8 |
        uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
inline uint32_t crc32(const uint8_t *p, size_t n) {
 uint32_t crc=0xffffffffu;
 for(size_t i=0;i<n;++i) {
  crc^=p[i];
  for(unsigned b=0;b<8;++b) crc=(crc>>1)^(0xedb88320u & (0u-(crc&1u)));
 }
 return ~crc;
}
inline bool validSize(size_t n) { return n>=minSize && n<=maxSize; }
inline bool valid(const uint8_t *p,size_t n) {
 if(!validSize(n) || le32(p)!=magic) return false;
 const size_t key=le32(p+4);
 if(key<minKey || key>maxKey || n!=prefix+key+4) return false;
 const uint8_t *der=p+prefix;
 // Check the outer DER SEQUENCE length. RSA key validation is in WebCrypto;
 // the future authentication backend must independently parse the key.
 if(der[0]!=0x30 || der[1]!=0x82 ||
    ((size_t(der[2])<<8)|der[3])!=key-4) return false;
 return crc32(p,n-4)==le32(p+n-4);
}
inline void wipe(void *p,size_t n) {
 volatile uint8_t *b=static_cast<volatile uint8_t*>(p);
 while(n--) *b++=0;
}
}

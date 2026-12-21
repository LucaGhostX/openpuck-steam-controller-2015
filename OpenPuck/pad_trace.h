#pragma once
#include <stdint.h>
#include <stddef.h>
#include <new>

namespace padtrace {
constexpr uint32_t legacyMagic = 0x31525450; // PTR1
constexpr uint32_t magic = 0x32525450; // PTR2
constexpr unsigned legacyCapacity = 640;
constexpr unsigned capacity = 480, eventCapacity = 1024;

// Right-pad motion and selected output events share the Pico microsecond clock.
enum Flag : uint16_t {
 Touch = 1u<<0, Mouse = 1u<<1, Counter = 1u<<2, Duplicate = 1u<<3,
 PendingTurn = 1u<<4, Gesture = 1u<<5, Coast = 1u<<6, Stationary = 1u<<7,
 PendingTime = 1u<<8, NewSource = 1u<<9, LinkReset = 1u<<10,
 TouchOverride = 1u<<11, PairingHold = 1u<<12, FilterClipped = 1u<<13,
 RightClick = 1u<<14, Disconnected = 1u<<15
};
struct Sample {
 uint32_t elapsedUs;
 uint16_t sequence, flags;
 int16_t rawX, rawY, stickX, stickY, velocityX, velocityY;
 uint32_t timestampUs=0, sampleUs=0;
 float rawVelocityX=0, rawVelocityY=0, filteredX=0, filteredY=0;
 uint8_t leftRole=0, rightRole=0, hapticPending=0, hapticSettings=0;
};
struct Header {
 uint32_t magic, count, overwritten, mode;
};
enum EventKind : uint8_t { Ds4Submit=1, HapticSubmit=2, HapticComplete=3 };
struct Event {
 uint32_t timestampUs;
 uint8_t kind, a, b, c;
 uint16_t x, y, z, w;
};
struct EventHeader { uint32_t count, overwritten; };
static_assert(sizeof(Sample)==48 && sizeof(Header)==16 &&
              sizeof(Event)==16 && sizeof(EventHeader)==8, "pad trace wire size");
constexpr size_t maxBytes=sizeof(Header)+sizeof(EventHeader)+
 capacity*sizeof(Sample)+eventCapacity*sizeof(Event);
inline size_t wireSize(const Header &h, const EventHeader &e={}) {
 return h.magic==legacyMagic ? sizeof(Header)+h.count*20u :
  sizeof(Header)+sizeof(EventHeader)+h.count*sizeof(Sample)+e.count*sizeof(Event);
}
inline bool validHeader(const Header &h,size_t size,const EventHeader &e={}) {
 const unsigned cap=h.magic==legacyMagic ? legacyCapacity : capacity;
 return (h.magic==legacyMagic || h.magic==magic) && h.count<=cap &&
        (!h.overwritten || h.count==cap) &&
        e.count<=eventCapacity && (!e.overwritten || e.count==eventCapacity) &&
        (h.magic!=legacyMagic || (!e.count && !e.overwritten)) &&
        size==wireSize(h,e);
}

// Core 0 owns this ring, including freezes, saves and host callbacks.
struct Ring {
 Sample *samples=nullptr;
 Event *events=nullptr;
 unsigned eventHead=0, eventCount=0;
 uint32_t eventOverwritten=0;
 unsigned head=0, count=0;
 uint32_t overwritten=0;
 uint8_t mode=0;
 bool active=false, frozen=false, provisional=false;
 Ring()=default;
 Ring(const Ring &)=delete;
 Ring &operator=(const Ring &)=delete;
 ~Ring() { delete[] samples; delete[] events; }
 void reset() {
  delete[] samples; samples=nullptr;
  delete[] events; events=nullptr; eventHead=eventCount=0; eventOverwritten=0;
  head=count=0; overwritten=0; mode=0; active=frozen=provisional=false;
 }
 // Reserve RAM only on an explicitly armed boot, never in the callback
 // or in ordinary gameplay/PS4 authentication sessions.
 bool start(uint8_t m) {
  reset();
  samples=new(std::nothrow) Sample[capacity];
  events=new(std::nothrow) Event[eventCapacity];
  if(!samples || !events) { reset(); return false; }
  mode=m; active=true; return true;
 }
 void push(const Sample &sample) {
  if(!active) return;
  samples[head]=sample;
  head=(head+1)%capacity;
  if(count<capacity) ++count;
  else if(overwritten!=UINT32_MAX) ++overwritten;
 }
 void pushEvent(const Event &event) {
  if(!active) return;
  events[eventHead]=event;
  eventHead=(eventHead+1)%eventCapacity;
  if(eventCount<eventCapacity) ++eventCount;
  else if(eventOverwritten!=UINT32_MAX) ++eventOverwritten;
 }
 const Event &eventAt(unsigned i) const {
  return events[(eventHead+eventCapacity-eventCount+i)%eventCapacity];
 }
 EventHeader eventHeader() const { return {eventCount,eventOverwritten}; }
 void freeze() { if(active) { active=false; frozen=true; } provisional=false; }
 void pauseForPairing() { if(active) { freeze(); provisional=true; } }
 void resumePairing() { if(provisional) { provisional=false; frozen=false; active=true; } }
 const Sample &at(unsigned i) const {
  return samples[(head+capacity-count+i)%capacity];
 }
 Header header() const { return {magic,count,overwritten,mode}; }
};
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
Ring &ring();
#endif
}

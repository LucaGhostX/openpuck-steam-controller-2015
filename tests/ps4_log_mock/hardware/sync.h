#pragma once
#include <stdint.h>
// Model nested IRQ masking and delivery of a pending IRQ on re-enable.
inline bool mockIrqDisabled=false;
inline void (*mockPendingIrq)()=nullptr;
inline uint32_t save_and_disable_interrupts(){
 const uint32_t previous=mockIrqDisabled;
 mockIrqDisabled=true;
 return previous;
}
inline void restore_interrupts(uint32_t previous){
 mockIrqDisabled=previous!=0;
 if(!mockIrqDisabled && mockPendingIrq){
  auto callback=mockPendingIrq;
  mockPendingIrq=nullptr;
  callback();
 }
}

#pragma once
#include <stdint.h>
#ifdef PORT_PS4_LOG
bool ps4AuthBegin();
bool ps4AuthEnabled();
uint16_t ps4AuthGet(uint8_t rid,uint8_t *buf,uint16_t size);
void ps4AuthSet(uint8_t rid,const uint8_t *buf,uint16_t size);
void ps4AuthWorker();
void ps4AuthPoll();
#endif

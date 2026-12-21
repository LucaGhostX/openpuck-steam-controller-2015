#include "ps4_auth.h"
#ifdef PORT_PS4_LOG
bool ps4AuthEnabled(){return false;}
uint16_t ps4AuthGet(uint8_t,uint8_t*,uint16_t){return 0;}
void ps4AuthSet(uint8_t,const uint8_t*,uint16_t){}
#endif

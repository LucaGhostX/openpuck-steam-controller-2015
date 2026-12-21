#pragma once
#include <cstring>
struct MockEEPROM {
 unsigned char data[256]{};
 void begin(size_t) {}
 template<class T> void get(int pos, T& out) { std::memcpy(&out,data+pos,sizeof out); }
 template<class T> void put(int pos,const T& in) { std::memcpy(data+pos,&in,sizeof in); }
 bool commit() { return true; }
};
extern MockEEPROM EEPROM;

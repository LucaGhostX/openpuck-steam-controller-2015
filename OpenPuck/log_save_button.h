#pragma once
#include <stdint.h>

namespace pslog {
constexpr uint8_t savePin=14;
class SaveButton {
 bool raw=false, stable=false;
 uint32_t changed=0;
public:
 bool pressed(bool down, uint32_t now) {
  if (down!=raw) { raw=down; changed=now; }
  if (stable!=raw && now-changed>=30u) {
   stable=raw;
   return stable;
  }
  return false;
 }
};
}

#pragma once
#include <stdint.h>
#include <stddef.h>
#include "config.h"

namespace pslog {
constexpr uint32_t magic = 0x31474c50; // PLG1
constexpr unsigned capacity = 512, packet = 63, chunk = 52;
constexpr uint8_t report = 0x40, version = 1;
enum Op : uint8_t { Info = 1, Read = 2, Arm = 3, Erase = 4, Cancel = 5, Auto = 6, Bootsel = 7, Settings = 8, Preview = 9, AuthBegin = 10, AuthChunk = 11, AuthCommit = 12, AuthCancel = 13, AuthErase = 14, DualTouch = 15, ControllerSettings = 16, HapticSettings = 17, HapticModeSettings = 18, PadInfo = 19, PadArm = 20, PadCancel = 21, PadRead = 22, PadErase = 23, RightPadDefault = 24 };
enum Status : uint8_t { Ok = 0, Busy = 1, Bad = 2, Io = 3, Unsupported = 4, NoSpace = 5 };
// Preview byte 40: zero is reserved by older firmware.
enum PreviewLink : uint8_t { LinkUnknown=0, LinkWaiting=1, LinkIdle=2, LinkReceiving=3 };
// PadInfo byte 38: capacity-check capability; byte 39: known/USB/PTR2 bits.
// Info byte 55: legacy 0/1, explicit RAM save 2, no diagnostics 3.
constexpr uint8_t captureUnavailable=3;
enum EventKind : uint8_t { Setup = 1, Bus = 2, Get = 3, Set = 4,
                         Mount = 5, Input = 6, Start = 7, End = 8, Control = 9, InputWindow = 10, GenericWindow = 11, AuthState = 12, HostWindow = 13, CoreWindow = 14, HostCommands = 15,
                         HostTiming = 16, HostCommandTiming = 17 };
constexpr uint16_t modeMask = (1u<<MODE_XBOX)|(1u<<MODE_SW_HORI)|(1u<<MODE_SW_PRO)|
 (1u<<MODE_DS4_GAME)|(1u<<MODE_PS3)|(1u<<MODE_XBOX_OG)|
 (1u<<MODE_DINPUT)|(1u<<MODE_SINPUT)|(1u<<MODE_GAMECUBE);
constexpr uint16_t legacyModeMask = modeMask | (1u<<MODE_PS5_GAME);
inline bool validMode(uint8_t m) { return m < 16 && (modeMask & (1u<<m)); }
struct Event {
 uint32_t ms;
 uint8_t kind, a, b, reserved;
 uint16_t x, y, z, w;
};
struct Header { uint32_t magic, sequence, count, dropped; };
static_assert(sizeof(Event) == 16 && sizeof(Header) == 16, "wire size");
constexpr uint32_t maxBytes = sizeof(Header) + capacity * sizeof(Event);
inline uint32_t read32(const uint8_t *p) {
 return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
inline void write32(uint8_t *p, uint32_t v) {
 for (unsigned i=0; i<4; ++i) p[i] = uint8_t(v >> (8*i));
}
inline bool validHeader(const Header &h, size_t size) {
 return h.magic == magic && h.sequence && h.count <= capacity && size == sizeof(Header) + h.count * sizeof(Event);
}
// Prefer a free slot; otherwise replace the oldest. Sequence zero means empty.
inline unsigned targetSlot(const uint32_t (&seq)[3]) {
 unsigned oldest=0;
 for (unsigned i=0; i<3; ++i) {
  if (!seq[i]) return i;
  if (seq[i] < seq[oldest]) oldest=i;
 }
 return oldest;
}
inline uint32_t nextSequence(const uint32_t (&seq)[3]) {
 uint32_t m=0;
 for (auto v:seq) if (v>m) m=v;
 return m == UINT32_MAX ? 0 : m+1;
}
}

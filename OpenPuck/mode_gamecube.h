#pragma once
#include "controllers.h"
#include "triton.h"

constexpr uint8_t GC_REPORT_ID = 0x21;
constexpr uint8_t GC_PAYLOAD_SIZE = 36;
constexpr uint8_t GC_PACKET_SIZE = GC_PAYLOAD_SIZE + 1;
// One physical controller, reported as port 1 of a four-port adapter.
void gamecubeBuildReport(const PuckInput &input, uint8_t (&out)[GC_PAYLOAD_SIZE], bool swap = true);

class GameCubeController : public IController {
 bool swap = true;
public:
 void setFaceSwap(bool value) { swap = value; }
 void begin() override;
 void task() override;
};
extern GameCubeController g_gamecubeCtl;

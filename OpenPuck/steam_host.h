#pragma once
#include <stdint.h>
void steamHostBegin();
// Call before starting the host worker.
void steamHostSetRightPadDefault(bool mouse);
void steamHostTask();
void steamHostSetDualTouch(uint8_t enabled);
void steamHostSetHaptics(uint8_t mode, uint8_t left, uint8_t right, uint8_t modes = 7);
// Diagnostics use a synchronized snapshot of the host task.
struct SteamHostStats { bool initialized; uint8_t interfaces; uint32_t reports, unlocks, failures, reportIntervalUs, imuConfigs, imuReports;
 uint32_t rawReports, mounts, unmounts, connects, disconnects, timeouts;
 uint32_t unlockRequests, maxReportGapMs, maxTaskGapMs, lastTaskMs; };
SteamHostStats steamHostStats();

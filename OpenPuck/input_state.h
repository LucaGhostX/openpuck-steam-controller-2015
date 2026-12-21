#pragma once
#include <stdint.h>
#include "triton.h"
// Single producer and consumer; retain the synchronized snapshot boundary.
struct InputSnapshot {
 PuckInput input;
 uint32_t sequence, report_ms;
 uint8_t mode_request;
 // Synthetic watchdog publications advance report_ms but are not RF input.
 bool connected, physical_report;
 bool receivingPhysicalInput(uint32_t now) const {
  return connected && physical_report && uint32_t(now-report_ms)<300u;
 }
};
void steamHostPublish(const PuckInput &input, bool connected, uint8_t mode_request, uint32_t now, bool physical_report);
InputSnapshot steamHostSnapshot();
// Acknowledgment only after the main loop consumes a pending request.
void steamHostAckMode(uint8_t mode);

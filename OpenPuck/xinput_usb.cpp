#include "xinput_auth.h"
// Authentication is disabled for this first PC-input build. Re-enable the upstream
// receive-length guard together with the future RP2040 crypto worker.
bool xinputAuthReceived(uint16_t) { return false; }

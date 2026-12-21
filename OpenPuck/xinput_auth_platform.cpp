#include "xinput_auth.h"
#include <hardware/sync.h>
#include <pico/unique_id.h>
#include <string.h>
uint32_t xinputAuthLock() { return save_and_disable_interrupts(); }
void xinputAuthUnlock(uint32_t mask) { restore_interrupts(mask); }
void xinputAuthBoardSerial(char serial[13])
{
 char id[17]; pico_get_unique_board_id_string(id, sizeof id);
 memcpy(serial, id + 4, 12); serial[12] = 0;
}
bool xinputAuthStartWorker() { return false; }
void xinputAuthNotify() {}
void xinputAuthYield() {}
// Disabled for this PC-input bring-up; never fabricate random material.
extern "C" bool xsm3_random_bytes(uint8_t *, size_t) { return false; }

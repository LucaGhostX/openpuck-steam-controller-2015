#include "identity.h"
#include <pico/unique_id.h>
char g_unit[17] = {};
void genSerial() { pico_get_unique_board_id_string(g_unit, sizeof g_unit); }

#include "input_state.h"
#include <pico/mutex.h>
PuckInput g_in[NSLOT] = {};
Slot g_slot[NSLOT] = {};
unsigned long g_connReplyMs[NSLOT] = {};
static InputSnapshot published{};
auto_init_mutex(inputMutex);
void steamHostPublish(const PuckInput &input, bool connected, uint8_t mode_request, uint32_t now, bool physical_report)
{
 mutex_enter_blocking(&inputMutex);
 published.input = input;
 published.connected = connected;
 published.report_ms = now;
 published.physical_report = physical_report;
 if (mode_request) published.mode_request = mode_request;
 ++published.sequence;
 mutex_exit(&inputMutex);
}
InputSnapshot steamHostSnapshot()
{
 mutex_enter_blocking(&inputMutex);
 InputSnapshot copy = published;
 mutex_exit(&inputMutex);
 return copy;
}
void steamHostAckMode(uint8_t mode)
{
 mutex_enter_blocking(&inputMutex);
 if (published.mode_request == mode) published.mode_request = 0;
 mutex_exit(&inputMutex);
}

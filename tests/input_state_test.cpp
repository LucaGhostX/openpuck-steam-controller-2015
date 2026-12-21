#include "input_state.h"
#include <cassert>
#include <cstdio>

int main()
{
 assert(!steamHostSnapshot().receivingPhysicalInput(0));
 PuckInput sample{};
 sample.buttons=TB_A;
 steamHostPublish(sample,true,0,UINT32_MAX-50,true);
 auto s=steamHostSnapshot();
 assert(s.connected && s.physical_report && s.input.buttons==TB_A);
 assert(s.receivingPhysicalInput(10)); // millis wrap
 assert(!s.receivingPhysicalInput(249));
 steamHostPublish({},true,0,249,false);
 s=steamHostSnapshot();
 assert(s.connected && !s.physical_report && !s.input.buttons);
 assert(s.report_ms==249 && !s.receivingPhysicalInput(249));
 steamHostPublish(sample,true,1,350,true);
 s=steamHostSnapshot();
 assert(s.receivingPhysicalInput(350) && s.mode_request==1);
 steamHostPublish({},false,0,351,false);
 s=steamHostSnapshot();
 assert(!s.connected && !s.receivingPhysicalInput(351) && s.mode_request==1);
 steamHostAckMode(1);
 assert(!steamHostSnapshot().mode_request);
 std::puts("Input snapshot: real/synthetic, wrap, release and acknowledgment passed");
}

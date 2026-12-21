#include "pad_trace.h"
#if defined(PORT_PS4_LOG) && !defined(PORT_NO_DIAGNOSTICS)
namespace padtrace {
static Ring buffer;
Ring &ring() { return buffer; }
}
#endif

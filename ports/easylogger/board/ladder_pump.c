#include "elog.h"
extern void elog_port_output(const char *log, size_t size);
void pump_ladder(void)
{
#if defined(ELOG_ASYNC_OUTPUT_ENABLE)
    char b[48]; size_t n;
    while ((n = elog_async_get_line_log(b, sizeof b)) != 0) elog_port_output(b, n);
#elif defined(ELOG_BUF_OUTPUT_ENABLE)
    elog_flush();
#endif
}

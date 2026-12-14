/* st_dbgtrace.c: stands in for ST's dbg_trace.c (printf over a UART with a 4 kB queue). The application's APP_DBG_MSG goes through printf;
 * here the characters land in a small ring (read it with a debugger: StDbg_ring) and a counter keeps how many were written. A line on the
 * board's serial console is a later step (README, limits). Built with the layer's force-included header and the application's folders. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "app_common.h"
#include "dbg_trace.h"
#include "st_vc.h"

#define RING 256u
char StDbg_ring[RING];
volatile uint32_t StDbg_written;

void DbgTraceInit(void) {}
const char *DbgTraceGetFileName(const char *fullpath)
{
    const char *s = strrchr(fullpath, '/');
    if (!s) s = strrchr(fullpath, '\\');
    return s ? s + 1 : fullpath;
}
size_t DbgTraceWrite(int handle, const unsigned char *buf, size_t n)
{
    (void)handle;
#ifdef ST_CONSOLE
    StCon_write((const char *)buf, (uint32_t)n);
#endif
    for (size_t i = 0; i < n; i++) StDbg_ring[(StDbg_written++) % RING] = (char)buf[i];
    return n;
}
void DbgTraceBuffer(const void *pBuffer, uint32_t len, const char *fmt, ...)
{
    (void)pBuffer; (void)len;
    va_list a; va_start(a, fmt); vprintf(fmt, a); va_end(a);
}
size_t _write(int handle, const unsigned char *buf, size_t n) { return DbgTraceWrite(handle, buf, n); }
/* TI's C library sends printf through libsysbm's write(), which talks to the debugger console (CIO) and waits for a debugger that is not there:
 * the first APP_DBG_MSG of ST's application stopped its task. This write() takes the library's place. */
int write(int fd, const char *buf, size_t n) { (void)fd; return (int)DbgTraceWrite(1, (const unsigned char *)buf, n); }

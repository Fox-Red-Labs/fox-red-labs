/* Fox Red Labs: sends the C library's stdout and stderr (printf in SQLite's speedtest1.c) to the console UART.
 * Only built with SPEED=1. TI's libsysbm would send them to a debugger host instead. */
#include <string.h>
#include "../shell/sqlshell.h"
int write(int fd, const char *buf, unsigned int n) { (void)fd; sh_write(buf, (int)n); return (int)n; }

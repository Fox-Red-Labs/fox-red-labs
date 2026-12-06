/* Fox Red Labs: SQLite on the LP-AM243 R5F core 0, bare metal. A line-at-a-time SQL prompt on the XDS110's second serial port.
 * Build: ports/sqlite/build.sh. Console: 115200 8N1. Echo is off (the host script sends whole lines); ".echo 1" turns it on. */
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "ti_drivers_config.h"
#include "ti_board_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"
#include <kernel/dpl/ClockP.h>
#include <kernel/dpl/DebugP.h>
#include <kernel/dpl/CycleCounterP.h>
#include "sqlite3.h"
#include "../shell/sqlshell.h"

#ifndef FRL_HEAP_BYTES
#define FRL_HEAP_BYTES (672u * 1024u)
#endif
static uint8_t frl_heap[FRL_HEAP_BYTES] __attribute__((aligned(64)));

#define UART0 0x02800000u
#define U_RHR (*(volatile uint32_t *)(UART0 + 0x00))
#define U_LSR (*(volatile uint32_t *)(UART0 + 0x14))
static int echo;

static void uart_put(char c) { while (!(U_LSR & 0x20u)) { } U_RHR = (uint32_t)(unsigned char)c; }
void sh_write(const char *s, int n) { for (int i = 0; i < n; i++) { if (s[i] == '\n') uart_put('\r'); uart_put(s[i]); } }
uint64_t sh_now_us(void) { return ClockP_getTimeUsec(); }
static int uart_get(void) { return (U_LSR & 1u) ? (int)(U_RHR & 0xffu) : -1; }

static void say(const char *s) { sh_write(s, (int)strlen(s)); }

#ifdef FRL_SPEEDTEST
extern int speedtest1_main(int argc, char **argv);
static void extra(const char *line) {
  if (!strncmp(line, ".speedtest ", 11)) {
    /* ".speedtest <size> <testset>": one run of speedtest1 in a memory database */
    static char buf[40]; strncpy(buf, line + 11, sizeof buf - 1);
    char *sp = strchr(buf, ' '); if (sp) *sp++ = 0;
    char *argv[10] = { "speedtest1", "--size", buf, "--testset", sp ? sp : "main", "--memdb", 0 };
    setvbuf(stdout, 0, _IONBF, 0);
    uint64_t t0 = sh_now_us(); int rc = speedtest1_main(6, argv);
    char b[64]; sqlite3_snprintf(sizeof b, b, "OK %d %llu\n", rc, (sqlite3_uint64)(sh_now_us() - t0)); say(b); return;
  }
  say("ERR unknown dot command\n");
}
#else
static void extra(const char *line) {
  if (!strcmp(line, ".echo 1")) { echo = 1; say("OK 0 0\n"); return; }
  if (!strcmp(line, ".echo 0")) { echo = 0; say("OK 0 0\n"); return; }
  say("ERR unknown dot command\n");
}
#endif

int main(void)
{
	System_init();
	Board_init();
	Drivers_open();
	Board_driversOpen();
	uint64_t t0 = sh_now_us();
	sqlite3_config(SQLITE_CONFIG_HEAP, frl_heap, (int)sizeof frl_heap, 64);
	if (sh_init() != SQLITE_OK) { say("ERR open failed\n"); for (;;) { } }
	sh_extra = extra;
	char b[200];
	sqlite3_snprintf(sizeof b, b, "\nSQLITE %s READY heap=%d init_us=%llu\n", sqlite3_libversion(), (int)sizeof frl_heap, (sqlite3_uint64)(sh_now_us() - t0));
	say(b);
	static char line[1024]; int n = 0;
	for (;;) {
		int c = uart_get();
		if (c < 0) continue;
		if (echo) uart_put((char)c);
		if (c == '\r' || c == '\n') { if (n == 0) continue; line[n] = 0; if (echo) uart_put('\n'); n = 0; sh_line(line); continue; }
		if (c == 8 || c == 127) { if (n) n--; continue; }
		if (n < (int)sizeof line - 1) line[n++] = (char)c;
	}
}

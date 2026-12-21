/*
 * tb_host.c: the harness API on the Mac, to check a test's answers before it goes to a board.
 * Cycle counts are fake (a counter); only the ok/FAIL checks and notes mean anything.
 *   clang -DHOST -Ilib <test sources> lib/tb_host.c -o /tmp/check && /tmp/check
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "tb.h"

static uint64_t fake;
static unsigned fails;
uint64_t tb_now(void) { return fake += 7; }
uint32_t tb_cpu_hz(void) { return 48000000u; }
void tb_start(const char *image) { printf("BENCH START %s (host check, cycles are not real)\n", image); }
void tb_say(const char *s) { printf("%s\n", s); }
void tb_info(const char *key, const char *fmt, ...)
{
	va_list ap;
	printf("I,%s,", key);
	va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
	printf("\n");
}
void tb_result(const char *suite, const char *test, uint64_t cycles, int ok, const char *note)
{
	printf("R,%s,%s,%llu,%s,%s\n", suite, test, (unsigned long long)cycles, ok ? "ok" : "FAIL", note ? note : "");
	fails += !ok;
}
void tb_done(void) { printf("BENCH DONE (%u failed)\n", fails); exit(fails ? 1 : 0); }
void tb_stack_paint(void) {}
uint32_t tb_stack_used(void) { return 0; }
uint32_t tb_stack_size(void) { return 0; }
void tb_ns(tb_note_t *n, const char *s) { while (*s && n->n < sizeof n->b - 1) n->b[n->n++] = *s++; n->b[n->n] = 0; }
void tb_nu(tb_note_t *n, uint32_t v) { char t[12]; snprintf(t, sizeof t, "%u", v); tb_ns(n, t); }
void tb_nx(tb_note_t *n, uint32_t v) { char t[12]; snprintf(t, sizeof t, "%08x", v); tb_ns(n, t); }
extern void *mainThread(void *);
int main(void) { mainThread(0); return 0; }

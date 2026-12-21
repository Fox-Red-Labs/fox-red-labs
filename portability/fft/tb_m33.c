/*
 * tb.c: the bench harness of cc2340r5/bench/lib/tb.h, for the LP-MSPM33C321A (Cortex-M33).
 * Same API (tb.h from that folder is used unchanged) so the shared test files build as they are.
 * The two differences: the cycle counter is the DWT (m33_timer.h), and the report is not sent on a
 * serial port (the Education BoosterPack covers the backchannel UART pins). It stays in the RAM array
 * tb_log, and tb_flag is 0x7B0D0001 when every test is done; the Mac reads both over the probe
 * (run_image.py --until tb_flag=0x7b0d0001 --text tb_log).
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "../coremark/mspm33c321a/m33_timer.h"
#include "tb.h"

#ifndef TB_LOG_BYTES
#define TB_LOG_BYTES 6144
#endif
#ifndef TB_BUILD_ID
#define TB_BUILD_ID "unknown"
#endif
#ifndef TB_OPT
#define TB_OPT "unknown"
#endif

char tb_log[TB_LOG_BYTES];
volatile uint32_t tb_flag;
static unsigned tb_len, tb_lost;
static uint32_t tb_count, tb_fails;
static const char *tb_image = "?";

extern void *mainThread(void *);

uint64_t tb_now(void) { return bench_cycles(); }
uint32_t tb_cpu_hz(void) { return CPU_HZ; }
void tb_say(const char *s) { (void)s; }

static void log_add(const char *s)
{
	unsigned n = (unsigned)strlen(s);
	if (tb_len + n + 2U > sizeof tb_log) { tb_lost++; return; }
	memcpy(tb_log + tb_len, s, n);
	tb_len += n;
	tb_log[tb_len++] = '\n';
	tb_log[tb_len] = 0;
}

void tb_info(const char *key, const char *fmt, ...)
{
	char b[160]; int k; va_list ap;
	k = snprintf(b, sizeof b, "I,%s,", key);
	if (k < 0 || k >= (int)sizeof b) return;
	va_start(ap, fmt); vsnprintf(b + k, sizeof b - (size_t)k, fmt, ap); va_end(ap);
	log_add(b);
}

void tb_result(const char *suite, const char *test, uint64_t cycles, int ok, const char *note)
{
	char b[200];
	snprintf(b, sizeof b, "R,%s,%s,%lu,%s,%s", suite, test, (unsigned long)cycles, ok ? "ok" : "FAIL", note ? note : "");
	log_add(b);
	tb_count++;
	if (!ok) tb_fails++;
}

void tb_ns(tb_note_t *n, const char *s) { while (*s && n->n < sizeof n->b - 1) n->b[n->n++] = *s++; n->b[n->n] = 0; }
void tb_nu(tb_note_t *n, uint32_t v)
{
	char t[11]; int i = 0;
	do { t[i++] = (char)('0' + v % 10U); v /= 10U; } while (v);
	while (i && n->n < sizeof n->b - 1) n->b[n->n++] = t[--i];
	n->b[n->n] = 0;
}
void tb_nx(tb_note_t *n, uint32_t v)
{
	for (int s = 28; s >= 0 && n->n < sizeof n->b - 1; s -= 4) n->b[n->n++] = "0123456789abcdef"[(v >> s) & 15U];
	n->b[n->n] = 0;
}

extern uint32_t __STACK_END;   /* top of .stack (TI linker) */
extern uint32_t __STACK_SIZE;  /* size of .stack, an absolute symbol */
#define STK_LOW ((uint32_t *)((uintptr_t)&__STACK_END - (uintptr_t)&__STACK_SIZE))
void tb_stack_paint(void)
{
	uint32_t *p = STK_LOW, sp;
	__asm volatile("mov %0, sp" : "=r"(sp));
	while ((uint32_t)p < sp - 64U) *p++ = 0xA5A5A5A5u;
}
uint32_t tb_stack_used(void)
{
	uint32_t *p = STK_LOW;
	while (p < &__STACK_END && *p == 0xA5A5A5A5u) p++;
	return (uint32_t)((uintptr_t)&__STACK_END - (uintptr_t)p);
}
uint32_t tb_stack_size(void) { return (uint32_t)(uintptr_t)&__STACK_SIZE; }

void tb_start(const char *image)
{
	tb_image = image;
	bench_timer_start();
	tb_info("image", "%s", image);
	tb_info("build", "%s", TB_BUILD_ID);
	tb_info("board", "lp_mspm33c321a");
	tb_info("optimization", "%s", TB_OPT);
	tb_info("compiler", "TI Arm Clang %d.%d.%d", __ti_major__, __ti_minor__, __ti_patchlevel__);
	tb_info("sdk", "mspm33_sdk_1_04_00_00 nortos");
	tb_info("cpu_hz", "%lu,CPU_HZ of the build", (unsigned long)CPU_HZ);
	tb_info("timer", "DWT CYCCNT; 1 tick = 1 CPU cycle");
}

void tb_done(void)
{
	tb_info("results", "%lu,%lu failed", (unsigned long)tb_count, (unsigned long)tb_fails);
	if (tb_lost) tb_info("log_lost_lines", "%u,raise TB_LOG_BYTES", tb_lost);
	tb_flag = 0x7B0D0001u;
	for (;;) { }
}

int main(void)
{
	SYSCFG_DL_init();
	mainThread(0);
	for (;;) { }
}

/*
 * tb.c: harness for the CC2340R5 and CC1354P10 bench images. See tb.h for the output format.
 * Built for both chips; the differences are the power driver names and two information lines.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <ti/drivers/UART2.h>
#include <ti/drivers/Power.h>
#include <ti/drivers/dpl/ClockP.h>
#include <ti/drivers/dpl/HwiP.h>
#include <ti/devices/DeviceFamily.h>
#if defined(DeviceFamily_CC13X4)
#include <ti/drivers/power/PowerCC26XX.h>
#define TB_DISALLOW_STANDBY PowerCC26XX_DISALLOW_STANDBY
#define TB_DISALLOW_IDLE    PowerCC26XX_DISALLOW_IDLE
#define TB_BOARD            "lp_cc1354p10_1"
#define TB_SDK              "simplelink_cc13xx_cc26xx_sdk_8_33_00_16 nortos"
#elif defined(DeviceFamily_CC27XX) || defined(DeviceFamily_CC27XXX10)
/* CC27xx: ti/drivers/Power.h already includes PowerCC27XX.h; the PowerLPF3 constraints are shared with the CC23xx. */
#define TB_DISALLOW_STANDBY PowerLPF3_DISALLOW_STANDBY
#define TB_DISALLOW_IDLE    PowerLPF3_DISALLOW_IDLE
#define TB_BOARD            "lp_em_cc2755p10"
#define TB_SDK              "simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos"
#else
#include <ti/drivers/power/PowerCC23X0.h>
#define TB_DISALLOW_STANDBY PowerLPF3_DISALLOW_STANDBY
#define TB_DISALLOW_IDLE    PowerLPF3_DISALLOW_IDLE
#define TB_BOARD            "lp_em_cc2340r5"
#define TB_SDK              "simplelink_lowpower_f3_sdk_9_21_00_36_LTS nortos"
#endif

#include "ti_drivers_config.h"
#include "bench_timer.h"
#include "tb.h"

#if defined(DeviceFamily_CC13X4)
/* Power policy for the CC1354P10 bench images (board/*.syscfg): does nothing, so an idle CPU spins and
 * never runs WFI; the board's debugger cannot attach to a chip that has idled. */
void tbBusyPolicy(void)
{
}
#endif

#ifndef TB_LOG_BYTES
#define TB_LOG_BYTES 4096
#endif
#ifndef TB_BUILD_ID
#define TB_BUILD_ID "unknown"
#endif
#ifndef TB_OPT
#define TB_OPT "unknown"
#endif
#define TB_REPEAT_SECONDS 10U

volatile uint32_t bench_wraps;
static UART2_Handle tb_uart;
static uint32_t tb_hz;
static const char *tb_image = "?";
static char tb_log[TB_LOG_BYTES];
static unsigned tb_len, tb_lost;
static uint32_t tb_count, tb_fails;

static void systick_isr(void)
{
	bench_wraps++;
}

uint64_t tb_now(void)
{
	return bench_cycles();
}

uint32_t tb_cpu_hz(void)
{
	return tb_hz;
}

static void send(const char *s, unsigned n)
{
	size_t w;

	if (tb_uart != NULL && n) {
		UART2_write(tb_uart, s, n, &w);
	}
}

/* Append to the RAM log; lines end in \r\n. */
static void log_add(const char *s)
{
	unsigned n = (unsigned)strlen(s);

	if (tb_len + n + 2U > sizeof tb_log) {
		tb_lost++;
		return;
	}
	memcpy(tb_log + tb_len, s, n);
	tb_len += n;
	tb_log[tb_len++] = '\r';
	tb_log[tb_len++] = '\n';
}

void tb_say(const char *s)
{
	send(s, (unsigned)strlen(s));
	send("\r\n", 2);
}

void tb_info(const char *key, const char *fmt, ...)
{
	char b[160];
	int k;
	va_list ap;

	k = snprintf(b, sizeof b, "I,%s,", key);
	if (k < 0 || k >= (int)sizeof b) {
		return;
	}
	va_start(ap, fmt);
	vsnprintf(b + k, sizeof b - (size_t)k, fmt, ap);
	va_end(ap);
	log_add(b);
}

void tb_result(const char *suite, const char *test, uint64_t cycles, int ok, const char *note)
{
	char b[200];

	/* 64-bit cycles printed in two parts: TI's printf handles %llu, but keep it simple and exact */
	if (cycles >= 1000000000ULL) {
		snprintf(b, sizeof b, "R,%s,%s,%lu%09lu,%s,%s", suite, test, (unsigned long)(cycles / 1000000000ULL),
			 (unsigned long)(cycles % 1000000000ULL), ok ? "ok" : "FAIL", note ? note : "");
	} else {
		snprintf(b, sizeof b, "R,%s,%s,%lu,%s,%s", suite, test, (unsigned long)cycles, ok ? "ok" : "FAIL",
			 note ? note : "");
	}
	log_add(b);
	tb_count++;
	if (!ok) {
		tb_fails++;
	}
}

void tb_ns(tb_note_t *n, const char *s)
{
	while (*s && n->n < sizeof n->b - 1) {
		n->b[n->n++] = *s++;
	}
	n->b[n->n] = 0;
}

void tb_nu(tb_note_t *n, uint32_t v)
{
	char t[11];
	int i = 0;

	do {
		t[i++] = (char)('0' + v % 10U);
		v /= 10U;
	} while (v);
	while (i && n->n < sizeof n->b - 1) {
		n->b[n->n++] = t[--i];
	}
	n->b[n->n] = 0;
}

void tb_nx(tb_note_t *n, uint32_t v)
{
	for (int s = 28; s >= 0 && n->n < sizeof n->b - 1; s -= 4) {
		n->b[n->n++] = "0123456789abcdef"[(v >> s) & 15U];
	}
	n->b[n->n] = 0;
}

extern uint32_t __stack;     /* low end of .stack (TI linker) */
extern uint32_t __STACK_END; /* top of .stack */

void tb_stack_paint(void)
{
	uint32_t *p = &__stack;
	uint32_t sp;

	__asm volatile("mov %0, sp" : "=r"(sp));
	while ((uint32_t)p < sp - 64U) {
		*p++ = 0xA5A5A5A5u;
	}
}

uint32_t tb_stack_used(void)
{
	uint32_t *p = &__stack;

	while (p < &__STACK_END && *p == 0xA5A5A5A5u) {
		p++;
	}
	return (uint32_t)((uintptr_t)&__STACK_END - (uintptr_t)p);
}

uint32_t tb_stack_size(void)
{
	return (uint32_t)((uintptr_t)&__STACK_END - (uintptr_t)&__stack);
}

void tb_start(const char *image)
{
	UART2_Params up;
	ClockP_FreqHz f;

	tb_image = image;
	Power_setConstraint(TB_DISALLOW_STANDBY);
	Power_setConstraint(TB_DISALLOW_IDLE);
	UART2_Params_init(&up);
	up.baudRate = 115200;
	tb_uart = UART2_open(CONFIG_UART2_0, &up);
	ClockP_getCpuFreq(&f);
	tb_hz = f.lo;
	HwiP_plug(INT_SYSTICK, (void *)systick_isr);
	bench_timer_start();
	tb_say("");
	tb_say("bench: running; the report follows when every test is done");

	tb_info("image", "%s", image);
	tb_info("build", "%s", TB_BUILD_ID);
	tb_info("board", "%s", TB_BOARD);
	tb_info("optimization", "%s", TB_OPT);
#if defined(__ti_major__)
	tb_info("compiler", "TI Arm Clang %d.%d.%d", __ti_major__, __ti_minor__, __ti_patchlevel__);
#elif defined(__GNUC__)
	tb_info("compiler", "GCC %s", __VERSION__);
#endif
	tb_info("sdk", "%s", TB_SDK);
	tb_info("cpu_hz", "%lu,ClockP_getCpuFreq", (unsigned long)tb_hz);
	tb_info("timer", "SysTick on the CPU clock with a wrap counter; 1 tick = 1 CPU cycle");
}

void tb_done(void)
{
	char b[80];

	tb_info("results", "%lu,%lu failed", (unsigned long)tb_count, (unsigned long)tb_fails);
	if (tb_lost) {
		tb_info("log_lost_lines", "%u,raise TB_LOG_BYTES", tb_lost);
	}
	for (unsigned pass = 1;; pass++) {
		send("\r\nBENCH START ", 14);
		send(tb_image, (unsigned)strlen(tb_image));
		send("\r\n", 2);
		snprintf(b, sizeof b, "I,pass,%u\r\n", pass);
		send(b, (unsigned)strlen(b));
		send(tb_log, tb_len);
		snprintf(b, sizeof b, "I,cycles_now,%lu\r\nBENCH DONE\r\n", (unsigned long)bench_cycles());
		send(b, (unsigned)strlen(b));
		uint64_t t = bench_cycles() + (uint64_t)tb_hz * TB_REPEAT_SECONDS;
		while (bench_cycles() < t) {
		}
	}
}

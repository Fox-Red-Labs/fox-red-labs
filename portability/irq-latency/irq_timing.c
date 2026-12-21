/*
 * Interrupt latency on an MSPM0 board, bare metal. The same program for MSPM0C1104, G3519, G3507, G5187 and L2228;
 * what differs per board is in boards/<board>.h. (The L1306 uses its own copy, mspm0l1306/bench/timing/main.c.)
 *
 * How the interrupt is raised: a spare interrupt line that the program does not use is pended in software with
 * NVIC_SetPendingIRQ(). The time is the timer value read just before the pend, minus the value read as the first
 * line of the handler. 200 samples; the best, the worst and the sample count are left in RAM (struct tm) and read
 * with a debugger. The number includes the pend store and one timer read.
 * The same file also times GPIO toggling and a timer read; those fields are not part of the interrupt row.
 */
#include "ti_msp_dl_config.h"
#include <stdint.h>
#include "board.h"

#define RUNS 5
#define N 2000

volatile struct {
	uint32_t magic;            /* 0x7141E001 when done */
	uint32_t cpuclk_hz;
	uint32_t clkstatus;
	uint32_t timer_read;       /* x100 cycles per bench_cycles() call (loop of 1000) */
	uint32_t empty_loop;       /* x100 cycles per iteration */
	uint32_t gpio_toggle_loop; /* x100 cycles per iteration */
	uint32_t gpio_toggle_str16;/* x100 cycles per store, 16 back-to-back STR to DOUTTGL31_0 in asm */
	uint32_t systick_pair;     /* cycles between two back-to-back timer reads */
	uint32_t irq_best;         /* cycles, pend to handler's first line, raw (includes one timer read) */
	uint32_t irq_worst;
	uint32_t irq_samples;
#ifdef EXTRA_MATH
	uint32_t sincos_sw;        /* x100 cycles per iteration, sinf + cosf of a float (TI Arm Clang libc) */
	uint32_t udiv_sw;          /* x100 cycles per iteration, 1000000007 / (7 + i) */
#endif
#ifdef DELAY_CHECK
	uint32_t delay_30000;      /* timer counts across delay_cycles(30000); a check that the timer runs at the CPU clock */
#endif
} tm;

static volatile uint32_t sink;
static volatile uint32_t isr_val;

/* The result goes with where the handler starts in flash: in the builds listed in README.md a handler that starts 4 bytes past a
 * multiple of 8 read 3 to 7 cycles higher than one on a multiple of 8 on the same board (L1306, L2228, G3507, G3519).
 * -DHANDLER_ALIGN=8 starts it on a multiple of 8 (G3519 -O3 and -O2: 36 became 31); without the define nothing changes. */
#ifdef HANDLER_ALIGN
__attribute__((aligned(HANDLER_ALIGN)))
#endif
void IRQ_HANDLER(void)
{
	isr_val = TIMER_NOW();
}

#ifdef TIMER_TIMG8
#define TIME_LOOP(field, n, body)                                         \
	do {                                                              \
		uint32_t best = UINT32_MAX;                               \
		for (int r = 0; r < RUNS; r++) {                          \
			uint32_t t0 = bench_cycles();                     \
			for (uint32_t i = 0; i < (n); i++) {              \
				body;                                     \
			}                                                 \
			uint32_t dt = (bench_cycles() - t0) & 0xFFFFu;    \
			if (dt < best) {                                  \
				best = dt;                                \
			}                                                 \
		}                                                         \
		tm.field = (uint32_t)(((uint64_t)best * 100U) / (n));     \
	} while (0)
#else
#define TIME_LOOP(field, n, body)                                         \
	do {                                                              \
		uint32_t best = UINT32_MAX;                               \
		for (int r = 0; r < RUNS; r++) {                          \
			uint64_t t0 = bench_cycles();                     \
			for (uint32_t i = 0; i < (n); i++) {              \
				body;                                     \
			}                                                 \
			uint32_t dt = (uint32_t)(bench_cycles() - t0);    \
			if (dt < best) {                                  \
				best = dt;                                \
			}                                                 \
		}                                                         \
		tm.field = (uint32_t)(((uint64_t)best * 100U) / (n));     \
	} while (0)
#endif

static uint32_t toggle_str16(void)
{
	volatile uint32_t *reg = &TOG_PORT->DOUTTGL31_0;
	uint32_t pin = TOG_PIN, best = UINT32_MAX;

	for (int r = 0; r < RUNS; r++) {
		uint32_t a = TIMER_NOW();
		__asm volatile(
			"str %1, [%0]\n str %1, [%0]\n str %1, [%0]\n str %1, [%0]\n"
			"str %1, [%0]\n str %1, [%0]\n str %1, [%0]\n str %1, [%0]\n"
			"str %1, [%0]\n str %1, [%0]\n str %1, [%0]\n str %1, [%0]\n"
			"str %1, [%0]\n str %1, [%0]\n str %1, [%0]\n str %1, [%0]\n"
			: : "l"(reg), "l"(pin) : "memory");
		uint32_t b = TIMER_NOW();
		uint32_t a2 = TIMER_NOW();
		uint32_t b2 = TIMER_NOW();
#ifdef TIMER_TIMG8
		{
			uint32_t dt = ((b - a) & 0xFFFFu) - ((b2 - a2) & 0xFFFFu);
			if (dt < best) {
				best = dt;
			}
		}
#else
		if (a > b && a2 > b2) { /* no wrap */
			uint32_t dt = (a - b) - (a2 - b2);
			if (dt < best) {
				best = dt;
			}
		}
#endif
	}
	return (best * 100U) / 16U;
}

int main(void)
{
	SYSCFG_DL_init();
	TOG_SETUP();

	bench_timer_start();
	tm.cpuclk_hz = CPUCLK_FREQ;
	CLKSTATUS_READ();

	TIME_LOOP(timer_read, 1000, sink = (uint32_t)bench_cycles());
	TIME_LOOP(empty_loop, 10000, __asm volatile("nop"));
	TIME_LOOP(gpio_toggle_loop, N, DL_GPIO_togglePins(TOG_PORT, TOG_PIN));
	tm.gpio_toggle_str16 = toggle_str16();
	DL_GPIO_clearPins(TOG_PORT, TOG_PIN);

	{
		uint32_t a = TIMER_NOW(), b = TIMER_NOW();
#ifdef TIMER_TIMG8
		tm.systick_pair = (b - a) & 0xFFFFu;
#else
		tm.systick_pair = a - b;
#endif
	}
#ifdef DELAY_CHECK
	{
		uint32_t a = TIMER_NOW();
		delay_cycles(30000);
		tm.delay_30000 = (TIMER_NOW() - a) & 0xFFFFu;
	}
#endif
#ifdef EXTRA_MATH
	{
		volatile float f = 0.0f;
		volatile uint32_t num = 1000000007U, den = 7U, q = 0;
		TIME_LOOP(sincos_sw, 200, f += sinf(0.01f * (float)i) + cosf(0.01f * (float)i));
		TIME_LOOP(udiv_sw, 2000, q += num / (den + i));
	}
#endif

	NVIC_SetPriority(SPARE_IRQ, 1);
	NVIC_EnableIRQ(SPARE_IRQ);
	{
		uint32_t best = UINT32_MAX, worst = 0, n = 0;

		for (int i = 0; i < 200; i++) {
			isr_val = 0xFFFFFFFFu;
			uint32_t t0 = TIMER_NOW();
			NVIC_SetPendingIRQ(SPARE_IRQ);
			__ISB();
			uint32_t t1 = isr_val;
#ifdef TIMER_TIMG8
			if (t1 == 0xFFFFFFFFu) {
				continue;
			}
			uint32_t dt = (t1 - t0) & 0xFFFFu; /* up-counting 16-bit timer */
#else
			if (t1 == 0xFFFFFFFFu || t1 > t0) {
				continue; /* SysTick wrapped in between: skip */
			}
			uint32_t dt = t0 - t1; /* SysTick counts down */
#endif
			best = dt < best ? dt : best;
			worst = dt > worst ? dt : worst;
			n++;
		}
		tm.irq_best = best;
		tm.irq_worst = worst;
		tm.irq_samples = n;
	}
	NVIC_DisableIRQ(SPARE_IRQ);
	tm.magic = 0x7141E001u;
	while (1) {
		END_IDLE();
	}
}

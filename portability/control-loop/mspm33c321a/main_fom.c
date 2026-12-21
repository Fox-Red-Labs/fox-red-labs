/* Control-loop figures of merit on the LP-MSPM33C321A (Cortex-M33 with FPU, 160 MHz), bare metal, code in flash:
   control_loop_max_rate (rate sweep) and control_loop_cpu_load (load pass). A retarget of mspm0g3519/bench/ctrl/main.c
   (its fom_isr, fom_poll, trial and main tail) onto this board's HSADC and DWT cycle counter, with the same fom.h
   (portability/fom/fom.h), the same foc.c and foc.h, and this board's Part C interrupt body (ctrl/main.c) as the loop.
   TIMA0_0 is the trigger timer (160 MHz, the CPU clock); its zero event, through event channel 1, starts an HSADC0
   conversion (SOC3, ADCIN3 = PA24, NOTHING DRIVEN FROM OUTSIDE: the input floats); the ADC interrupt 1 runs one
   FOC step (single-precision float on the FPU) and writes the compare value. The sweep finds the shortest period
   with no missed period in 1,000; the load pass then runs at fom_load_period() and times the CPU taken from the
   main loop. Results in the array fom (48 words), read with the debugger. Build: tools/build_ctrl.sh O2 main_fom.c */
#include "ti_msp_dl_config.h"
#include <math.h>
#include <stdint.h>
#include "m33_timer.h"
#include "foc.h"
#include "foc.c"
#include "fom.h"

static foc_t foc;
volatile uint32_t isink;
volatile uint32_t fom[FOM_WORDS];
volatile uint32_t tim_per_100k_cyc;
static volatile uint32_t g_load;
static volatile float f_per_f;
static volatile struct {
	uint32_t irqs, per, c_prev, late, wr_late, ovf;
	uint32_t work_sum, work_max, body_sum, body_max, body_min;
	uint32_t c_in_last, c_exit_last;
} f;
static struct { uint32_t gaps, gap_sum, gap_max, it_min, it_max; } pq;
static uint32_t f_thr;

static inline uint32_t cnt(void) { return DWT->CYCCNT; }
#define CYC(a, b) ((uint32_t)((b) - (a)))   /* DWT counts up: cycles from read a to the later read b */

static void fom_body(uint32_t b)
{
	f.body_sum += b;
	if (b > f.body_max) f.body_max = b;
	if (b < f.body_min) f.body_min = b;
}

void HSADC0_INST_INT1_IRQHandler(void)
{
	uint32_t c_in = cnt();
	uint32_t t_in = DL_Timer_getTimerCount(TIMER_0_INST);
	uint32_t adc = DL_HSADC_getResult(HSADC0_RESULT_INST, DL_HSADC_SOC_NUMBER3);
	float i_a = ((float)adc - 2048.0f) * (1.0f / 2048.0f);
	foc_step(&foc, i_a, -0.5f * i_a, (float)f.irqs * 0.01f);
	DL_Timer_setCaptureCompareValue(TIMER_0_INST, (uint32_t)(foc.da * f_per_f), DL_TIMER_CC_0_INDEX);
	uint32_t c_wr = cnt();
	DL_HSADC_InterruptStatusClear(HSADC0_INST, DL_HSADC_INT_1);
	DL_HSADC_InterruptOverflowStatusClear(HSADC0_INST, DL_HSADC_INT_1);
	isink = DL_HSADC_getInterruptResultReadyStatus(HSADC0_INST, DL_HSADC_INT_1);
	NVIC_ClearPendingIRQ(HSADC0_INST_INT1_IRQN);
	uint32_t c_end = cnt();
	/* checks, not part of the loop */
	uint32_t n = f.irqs, per = f.per;
	if (n && CYC(f.c_prev, c_in) > per + per / 2u) f.late++;
	f.c_prev = c_in;
	if (t_in + CYC(c_in, c_wr) >= per) f.wr_late++;
	if (DL_HSADC_InterruptOverflowStatus(HSADC0_INST, DL_HSADC_INT_1)) {
		f.ovf++;
		DL_HSADC_InterruptOverflowStatusClear(HSADC0_INST, DL_HSADC_INT_1);
	}
	f.irqs = ++n;
	if (n >= FOM_N_IRQ) {
		NVIC_DisableIRQ(HSADC0_INST_INT1_IRQN);
		DL_TimerA_stopCounter(TIMER_0_INST);
	}
	if (g_load) {
		uint32_t w = CYC(c_in, c_end);
		f.work_sum += w;
		if (w > f.work_max) f.work_max = w;
		if (n > 1u) fom_body(CYC(f.c_in_last, f.c_exit_last));
		f.c_in_last = c_in;
		f.c_exit_last = cnt();
	}
}

static void __attribute__((noinline)) fom_poll(uint32_t n, uint32_t thr, uint32_t guard)
{
	uint32_t m = 0, prev = cnt(), d = 0, el = 0, mn1 = 0xFFFFFFFFu, mx = 0, gn = 0, gs = 0, gm = 0;
	for (;;) {
		if (d > thr) { gn++; gs += d; if (d > gm) gm = d; }
		else { if (d - 1u < mn1) mn1 = d - 1u; if (d > mx) mx = d; }
		if (f.irqs >= FOM_N_IRQ || n == 0u || el >= guard) break;
		uint32_t now = cnt();
		d = CYC(prev, now) & m;
		m = 0xFFFFFFFFu; prev = now; el += d; n--;
	}
	pq.gaps = gn; pq.gap_sum = gs; pq.gap_max = gm; pq.it_min = mn1 + 1u; pq.it_max = mx;
}

static int trial(uint32_t period, uint32_t *why)
{
	DL_TimerA_stopCounter(TIMER_0_INST);
	uint32_t s0 = cnt();
	while (CYC(s0, cnt()) < 1024u) { }   /* let a conversion started before the stop finish */
	DL_Timer_setLoadValue(TIMER_0_INST, period - 1u);
	DL_Timer_setTimerCount(TIMER_0_INST, 0);
	DL_Timer_setCaptureCompareValue(TIMER_0_INST, period / 2u, DL_TIMER_CC_0_INDEX);
	foc_init(&foc);
	f_per_f = (float)period;
	f.per = period; f.irqs = 0; f.late = 0; f.wr_late = 0; f.ovf = 0;
	f.work_sum = 0; f.work_max = 0; f.body_sum = 0; f.body_max = 0; f.body_min = 0xFFFFFFFFu;
	(void)DL_HSADC_getResult(HSADC0_RESULT_INST, DL_HSADC_SOC_NUMBER3);
	DL_HSADC_InterruptStatusClear(HSADC0_INST, DL_HSADC_INT_1);
	DL_HSADC_InterruptOverflowStatusClear(HSADC0_INST, DL_HSADC_INT_1);
	isink = DL_HSADC_getInterruptResultReadyStatus(HSADC0_INST, DL_HSADC_INT_1);
	NVIC_ClearPendingIRQ(HSADC0_INST_INT1_IRQN);
	NVIC_EnableIRQ(HSADC0_INST_INT1_IRQN);
	DL_TimerA_startCounter(TIMER_0_INST);
	fom_poll(0xFFFFFFFFu, f_thr, 2u * CPUCLK_FREQ);          /* guard 2 s */
	DL_TimerA_stopCounter(TIMER_0_INST);
	NVIC_DisableIRQ(HSADC0_INST_INT1_IRQN);
	if (g_load && f.irqs) fom_body(CYC(f.c_in_last, f.c_exit_last));
	uint32_t w = 0;
	if (f.irqs < FOM_N_IRQ) w |= FOM_WHY_SHORT;
	if (f.late) w |= FOM_WHY_LATE;
	if (f.wr_late) w |= FOM_WHY_WRITE;
	if (DL_HSADC_InterruptOverflowStatus(HSADC0_INST, DL_HSADC_INT_1)) f.ovf++;
	if (f.ovf) w |= FOM_WHY_OVF;
	*why = w;
	return w == 0u;
}

static uint32_t timer_vs_cpu(void)
{
	__disable_irq();
	uint32_t s0 = DWT->CYCCNT, t0 = DL_Timer_getTimerCount(TIMER_0_INST), prev = t0, wraps = 0, t;
	uint32_t per = DL_Timer_getLoadValue(TIMER_0_INST) + 1u;
	while ((DWT->CYCCNT - s0) < 100000u) {
		t = DL_Timer_getTimerCount(TIMER_0_INST);
		if (t < prev) wraps++;
		prev = t;
	}
	uint32_t s1 = DWT->CYCCNT;
	t = DL_Timer_getTimerCount(TIMER_0_INST);
	if (t < prev) wraps++;
	__enable_irq();
	uint32_t dt = wraps * per + t - t0, ds = s1 - s0;
	return (uint32_t)(((uint64_t)dt * 100000u) / ds);
}

int main(void)
{
	SYSCFG_DL_init();
	bench_timer_start();
	volatile uint32_t *b = &fom[FOM_BLK(0)];
	uint32_t why = 0, p;
	DL_TimerA_startCounter(TIMER_0_INST);
	tim_per_100k_cyc = timer_vs_cpu();    /* the ADC interrupt is not enabled yet */
	DL_TimerA_stopCounter(TIMER_0_INST);
	fom[FOM_CPU_HZ] = CPUCLK_FREQ;
	fom[FOM_TIMER_HZ] = CPUCLK_FREQ;
	fom[FOM_P100K] = CPUCLK_FREQ / 100000u;
	f.irqs = 0;
	__disable_irq();
	fom_poll(1001u, 0xFFFFFFFFu, 0xFFFFFFFFu);            /* 1,000 whole steps, interrupts off */
	__enable_irq();
	fom[FOM_LOOP_MIN] = pq.it_min;
	fom[FOM_LOOP_MAX] = pq.it_max;
	f_thr = 2u * pq.it_max + 8u;
	fom[FOM_N_MATH] = 1;
	fom[FOM_LAYOUT] = 1;
	b[FOM_MATH] = 16u;
	fom_sweep(b, trial, CPUCLK_FREQ / 10000u, 16u, 65535u);
	p = fom_load_period(b, CPUCLK_FREQ / 100000u);
	b[FOM_LOAD_PER] = p;
	if (p) {
		g_load = 1;
		(void)trial(p, &why);
		g_load = 0;
		b[FOM_IRQS] = f.irqs; b[FOM_LATE] = f.late; b[FOM_WR_LATE] = f.wr_late; b[FOM_OVF] = f.ovf;
		b[FOM_GAPS] = pq.gaps; b[FOM_GAP_SUM] = pq.gap_sum; b[FOM_GAP_MAX] = pq.gap_max;
		b[FOM_BODY_SUM] = f.body_sum; b[FOM_BODY_MAX] = f.body_max; b[FOM_BODY_MIN] = f.body_min;
		b[FOM_WORK_SUM] = f.work_sum; b[FOM_WORK_MAX] = f.work_max;
	}
	fom[FOM_MAGIC_I] = FOM_MAGIC;
	while (1) { __WFI(); }
}

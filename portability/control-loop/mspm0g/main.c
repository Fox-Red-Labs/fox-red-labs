/* Control benchmarks on the LP-MSPM0G3507, bare metal, code in flash (2 wait states at 80 MHz).
   The same tests as c2000-launchpad/bench/ctrl/main.c on the LAUNCHXL-F2800137, with the same
   foc.c and foc.h (byte for byte; build.sh checks the SHA-1), so the chips can be compared.
   Clock: SYSPLL, MCLK 80 MHz (TI example sysctl_mclk_syspll). Peripherals: syscfg/ctrl_g3507.syscfg.
   Cycles: SysTick on the CPU clock (../sdk-common/bench_timer.h); the Cortex-M0+ has no cycle counter.
   Results are left in RAM (struct r) and read with the debugger.
   No FPU: every float operation is a C library call. Two builds, as the C2000's TMU and C-library builds:
     sw (default): sinf, cosf, sqrtf and divide from TI Arm Clang's C library.
     hw (-DHW_MATH): sine, cosine, square root and divide on MATHACL through the float wrappers in
        hwmath.h; foc.c is compiled with sinf and cosf renamed to them. atan2f stays the C library.
   A: math functions, cycles per call (256 inputs, best of 5 passes) and worst error against double.
   B: one FOC step (foc.c), cycles per step.
   C: control loop. TIMA0 is the PWM: it counts up at 80 MHz, 1,600 clocks a period (50 kHz), and its
      zero event, through event channel 1, starts an ADC conversion (PA25, channel 2, nothing wired).
      The ADC's MEM0 interrupt reads TIMA0's counter on its first line (trigger to code), reads the
      sample, runs one FOC step, writes TIMA0's compare value and reads the counter again (trigger to
      new PWM value). The step takes longer than a 50 kHz period on this chip, so the counter wraps
      while the interrupt runs: SysTick counts the whole periods in between, and the triggers that
      arrive meanwhile are dropped (ADC flag and NVIC pending cleared at the end), so every timed
      interrupt starts from a fresh trigger. 1,000 interrupts; min, max, mean in timer clocks.
   Figures of merit (added 2026-10-08, portability/fom/fom.h): after Part C, a rate sweep (the shortest PWM
   period with no missed period in 1,000 interrupts) and a CPU-load pass at 100 kHz when the highest rate
   is 200 kHz or more, else at half the highest rate (fom_load_period, fom.h), with this build's math (FOM_MATH = 16 + variant). Results in the array fom (48
   words), read with the debugger like r. The handler name is fixed, so the ADC interrupt tests g_fom once
   at its top and branches to fom_isr(). Part C carries that one test and branch (two loads, a compare and
   a branch: 6 to 8 cycles, more with flash wait states), so its figures are comparable within this
   image, and 6 to 8 cycles above runs of the image before 2026-10-08. */
#include "ti_msp_dl_config.h"
#include <math.h>
#include <stdint.h>
#include "bench_timer.h"
#include "foc.h"
#include "fom.h"
#ifdef IQ_MATH
/* Fixed-point build (build.sh variant iq, iq-sw, iq-hw): foc_iq.c, the same FOC step in _iq24 with TI's
   IQmath, and Part A times IQmath's _IQsin, _IQcos, _IQatan2, _IQsqrt and _IQdiv on the same inputs.
   The library linked decides the hardware (rts: software; mathacl: MATHACL, G3507 only). The timing
   loops, the interrupt and struct r are unchanged; only the arithmetic inside them is fixed point. */
#include "foc_iq.h"
#define IQ2D(x) ((double)(x) * (1.0 / 16777216.0))   /* _iq24 to double, exact */
#endif
#ifdef HW_MATH
#include "hwmath.h"
#define SINF hw_sinf
#define COSF hw_cosf
#define SQRTF hw_sqrtf
#define DIVF(a, b) hw_divf((a), (b))
#define VARIANT 1u
#else
#define SINF sinf
#define COSF cosf
#define SQRTF sqrtf
#define DIVF(a, b) ((a) / (b))
#ifdef IQ_VARIANT
#define VARIANT IQ_VARIANT        /* 2 IQmath software, 3 IQmath on MATHACL; set by build.sh */
#else
#define VARIANT 0u
#endif
#endif

#define N_ANG 256
#define N_IRQ 1000
#ifndef PWM_PERIOD
#define PWM_PERIOD 1600u          /* timer clocks per PWM period; set by build.sh */
#endif
#define MAGIC 0xC0DE3507u

static inline uint32_t cyc(void) { return (uint32_t)bench_cycles(); }

volatile struct {
	uint32_t magic;               /* 0xC0DE3507 when done */
	uint32_t cpuclk_hz;
	uint32_t variant;             /* 0 C library (sw), 1 MATHACL (hw) */
	uint32_t overhead, sin, cos, atan2, sqrt, div, foc;   /* tenths of a cycle per call */
	uint32_t raw_sincos, raw_sqrt, raw_div;               /* tenths: MATHACL alone, fixed point (hw build) */
	float err_sin, err_cos, err_atan2, err_sqrt;          /* worst |float - double| */
	float err_div_rel;                                    /* worst |float - double| / |double| */
	uint32_t tim_per_100k_cyc;    /* TIMA0 clocks per 100,000 CPU cycles (expect 100,000) */
	uint32_t period;              /* PWM period in timer clocks */
	uint32_t load;                /* TIMA0 LOAD read back (expect period - 1) */
	uint32_t entry_min, entry_max, exit_min, exit_max;
	uint32_t entry_sum, exit_sum, irqs;
	uint32_t span_max;            /* most whole PWM periods one interrupt spanned, trigger to new value */
	uint32_t skipped;             /* triggers dropped while interrupts ran, total */
	uint32_t timeout;             /* 1 if Part C stopped before N_IRQ interrupts */
	uint32_t last_adc;
	float last_da;
	uint32_t exit_first;          /* trigger to new PWM value on the first interrupt (theta = 0) */
	uint32_t exit_min_rest;       /* the same, smallest over interrupts 2 to 1,000 */
} r;
volatile float sink;
volatile uint32_t isink;

#ifdef IQ_MATH
static _iq ang[N_ANG], vals[N_ANG];
static foc_iq_t foc;
#else
static float ang[N_ANG], vals[N_ANG];
static foc_t foc;
#endif

#define TIME_LOOP(result, body) do {                          \
    uint32_t best = 0xFFFFFFFFu; int pass;                    \
    for (pass = 0; pass < 5; pass++) {                        \
        int i; uint32_t t0 = cyc();                           \
        for (i = 0; i < N_ANG; i++) { body; }                 \
        uint32_t t = cyc() - t0;                              \
        if (t < best) best = t;                               \
    }                                                         \
    result = (best * 10u) / N_ANG; /* tenths of a cycle */    \
} while (0)

volatile uint32_t fom[FOM_WORDS];     /* figures of merit, read by the debugger (mdw <address of fom> 48) */
static volatile uint32_t g_fom;       /* 1: the interrupt runs fom_isr() */
static volatile uint32_t g_load;      /* 1: fom_isr() also times its own work and body (load pass) */
static volatile struct {
	uint32_t irqs, per, c_prev, late, wr_late, ovf;
	uint32_t work_sum, work_max, body_sum, body_max, body_min;
	uint32_t c_in_last, c_exit_last;  /* load pass: the previous interrupt's first and last stamps */
} f;
static volatile float f_per_f;        /* the trial's period as a float, for the duty (float builds) */
static struct { uint32_t gaps, gap_sum, gap_max, it_min, it_max; } pq;   /* main-loop poll */
static uint32_t f_thr;                /* a poll step longer than this is a time the CPU was taken away */

#define CYC(a, b) (((a) - (b)) & 0xFFFFFFu)   /* SysTick counts down: cycles from read a to the later read b */

/* first line to last line of one interrupt into the body sum, max and min (load pass). Called for
   interrupt k in interrupt k + 1's checks, and for the last one by trial(), so the sums cost no time
   after the c_exit stamp. */
static void fom_body(uint32_t b)
{
	f.body_sum += b;
	if (b > f.body_max) f.body_max = b;
	if (b < f.body_min) f.body_min = b;
}

/* The loop work of Part C's interrupt (same ADC read, FOC step, duty write, flag clears and read-back),
   with the period the trial set instead of PWM_PERIOD, stamped by SysTick. The angle is this trial's
   interrupt count x 0.01, as Part C's. */
static void __attribute__((noinline)) fom_isr(void)
{
	uint32_t c_in = SysTick->VAL;
	uint32_t t_in = DL_Timer_getTimerCount(PWM_0_INST);
	uint32_t adc = DL_ADC12_getMemResult(ADC12_0_INST, DL_ADC12_MEM_IDX_0);
#ifdef IQ_MATH
	_iq i_a = ((int32_t)adc - 2048) * (1 << 13);
	foc_iq_step(&foc, i_a, -_IQdiv2(i_a), (_iq)f.irqs * _IQ(0.01));
	/* unsigned so a long period cannot overflow into undefined behaviour; the same value as Part C's
	   signed form for every positive duty below 2^31 / period (the iq sweeps stay at or below 10 kHz) */
	DL_Timer_setCaptureCompareValue(PWM_0_INST, foc.da <= 0 ? 0u : ((uint32_t)(foc.da >> 8) * f.per) >> 16, DL_TIMER_CC_0_INDEX);
#else
	float i_a = ((float)adc - 2048.0f) * (1.0f / 2048.0f);
	foc_step(&foc, i_a, -0.5f * i_a, (float)f.irqs * 0.01f);
	DL_Timer_setCaptureCompareValue(PWM_0_INST, (uint32_t)(foc.da * f_per_f), DL_TIMER_CC_0_INDEX);
#endif
	uint32_t c_wr = SysTick->VAL;
	DL_ADC12_clearInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED | DL_ADC12_INTERRUPT_OVERFLOW);
	isink = DL_ADC12_getRawInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED);
	NVIC_ClearPendingIRQ(ADC12_0_INST_INT_IRQN);
	uint32_t c_end = SysTick->VAL;
	/* checks, not part of the loop. Part C's clear above also clears the overflow flag, so an overflow
	   is seen here only when it was set between that clear and this line; trial() reads it at the end. */
	uint32_t n = f.irqs, per = f.per;
	if (n && CYC(f.c_prev, c_in) > per + per / 2u) f.late++;
	f.c_prev = c_in;
	if (t_in + CYC(c_in, c_wr) >= per) f.wr_late++;
	if (DL_ADC12_getRawInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_OVERFLOW)) {
		f.ovf++;
		DL_ADC12_clearInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_OVERFLOW);
	}
	f.irqs = ++n;
	if (n >= FOM_N_IRQ) {             /* a loop slower than its period cannot keep the CPU */
		NVIC_DisableIRQ(ADC12_0_INST_INT_IRQN);
		DL_Timer_stopCounter(PWM_0_INST);
	}
	if (g_load) {
		uint32_t w = CYC(c_in, c_end);
		f.work_sum += w;
		if (w > f.work_max) f.work_max = w;
		if (n > 1u) fom_body(CYC(f.c_in_last, f.c_exit_last));   /* the previous interrupt's body */
		f.c_in_last = c_in;
		f.c_exit_last = SysTick->VAL;     /* c_exit, the last line: only a store follows it */
	}
}

void ADC12_0_INST_IRQHandler(void)
{
	if (__builtin_expect(g_fom != 0u, 0)) { fom_isr(); return; }   /* the one test Part C carries */
	uint32_t t_in = DL_Timer_getTimerCount(PWM_0_INST);   /* clocks since the zero that started the conversion */
	uint32_t s_in = SysTick->VAL;
	uint32_t adc = DL_ADC12_getMemResult(ADC12_0_INST, DL_ADC12_MEM_IDX_0);
#ifdef IQ_MATH
	_iq i_a = ((int32_t)adc - 2048) * (1 << 13);          /* (adc - 2048) / 2048 in _iq24 */
	foc_iq_step(&foc, i_a, -_IQdiv2(i_a), (_iq)r.irqs * _IQ(0.01));
	/* duty x period; a negative duty gives 0, as the float build's float-to-unsigned conversion does */
	DL_Timer_setCaptureCompareValue(PWM_0_INST, foc.da <= 0 ? 0u : (uint32_t)(((foc.da >> 8) * (int32_t)PWM_PERIOD) >> 16), DL_TIMER_CC_0_INDEX);
#else
	float i_a = ((float)adc - 2048.0f) * (1.0f / 2048.0f);
	foc_step(&foc, i_a, -0.5f * i_a, (float)r.irqs * 0.01f);
	DL_Timer_setCaptureCompareValue(PWM_0_INST, (uint32_t)(foc.da * PWM_PERIOD), DL_TIMER_CC_0_INDEX);
#endif
	uint32_t t_raw = DL_Timer_getTimerCount(PWM_0_INST);
	uint32_t s_out = SysTick->VAL;
	/* Whole periods between the two counter reads: SysTick (24 bits, counting down) gives the elapsed
	   cycles, the counter difference the part period; the rest is a multiple of the period. */
	int32_t x = (int32_t)((s_in - s_out) & 0xFFFFFFu) + (int32_t)t_in - (int32_t)t_raw;
	uint32_t wraps = (uint32_t)((x + (int32_t)PWM_PERIOD / 2) / (int32_t)PWM_PERIOD);
	uint32_t t_out = t_raw + wraps * PWM_PERIOD;
	if (r.irqs < N_IRQ) {
		if (t_in < r.entry_min) r.entry_min = t_in;
		if (t_in > r.entry_max) r.entry_max = t_in;
		if (t_out < r.exit_min) r.exit_min = t_out;
		if (t_out > r.exit_max) r.exit_max = t_out;
		if (r.irqs == 0) r.exit_first = t_out;
		else if (t_out < r.exit_min_rest) r.exit_min_rest = t_out;
		if (wraps > r.span_max) r.span_max = wraps;
		r.skipped += wraps;
		r.entry_sum += t_in; r.exit_sum += t_out; r.irqs++;
	}
	r.last_adc = adc;
	/* Drop any conversion that finished while this ran, so the next interrupt starts from a fresh
	   trigger. Clear the ADC flags first and read back (the write has landed), then the NVIC. */
	DL_ADC12_clearInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED | DL_ADC12_INTERRUPT_OVERFLOW);
	isink = DL_ADC12_getRawInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED);
	NVIC_ClearPendingIRQ(ADC12_0_INST_INT_IRQN);
}

/* TIMA0 clocks per 100,000 CPU cycles, interrupts off, counting the counter's wraps by polling. */
static uint32_t timer_vs_cpu(void)
{
	__disable_irq();
	uint32_t s0 = SysTick->VAL, t0 = DL_Timer_getTimerCount(PWM_0_INST), prev = t0, wraps = 0, t;
	while (((s0 - SysTick->VAL) & 0xFFFFFFu) < 100000u) {
		t = DL_Timer_getTimerCount(PWM_0_INST);
		if (t < prev) wraps++;
		prev = t;
	}
	uint32_t s1 = SysTick->VAL;
	t = DL_Timer_getTimerCount(PWM_0_INST);
	if (t < prev) wraps++;
	__enable_irq();
	uint32_t dt = wraps * PWM_PERIOD + t - t0, ds = (s0 - s1) & 0xFFFFFFu;
	return (uint32_t)(((uint64_t)dt * 100000u) / ds);
}

/* Main-loop poll: read SysTick, subtract the previous read, compare. A step longer than thr is a time
   the CPU was taken away (interrupt entry, handler and return, plus one step). Runs n steps, or until
   1,000 interrupts, or until guard cycles have passed. The first step is set to 0 by m, so every step
   counted is a whole one. The same code times the steps with interrupts off (thr above any step). */
static void __attribute__((noinline)) fom_poll(uint32_t n, uint32_t thr, uint32_t guard)
{
	uint32_t m = 0, prev = SysTick->VAL, d = 0, el = 0, mn1 = 0xFFFFFFFFu, mx = 0, gn = 0, gs = 0, gm = 0;
	for (;;) {
		if (d > thr) { gn++; gs += d; if (d > gm) gm = d; }
		else { if (d - 1u < mn1) mn1 = d - 1u; if (d > mx) mx = d; }   /* d = 0 (the first) changes nothing */
		if (f.irqs >= FOM_N_IRQ || n == 0u || el >= guard) break;
		uint32_t now = SysTick->VAL;
		d = CYC(prev, now) & m;
		m = 0xFFFFFFu; prev = now; el += d; n--;
	}
	pq.gaps = gn; pq.gap_sum = gs; pq.gap_max = gm; pq.it_min = mn1 + 1u; pq.it_max = mx;
}

/* One trial for fom_sweep(): 1,000 periods of `period` timer clocks (= CPU cycles: tim_per_100k_cyc). */
static int trial(uint32_t period, uint32_t *why)
{
	DL_Timer_stopCounter(PWM_0_INST);
	uint32_t s0 = SysTick->VAL;
	while (CYC(s0, SysTick->VAL) < 256u) { }   /* let a conversion started before the stop finish */
	DL_Timer_setLoadValue(PWM_0_INST, period - 1u);           /* up counting: 0 .. LOAD, then zero */
	DL_Timer_setTimerCount(PWM_0_INST, 0);
	DL_Timer_setCaptureCompareValue(PWM_0_INST, period / 2u, DL_TIMER_CC_0_INDEX);
#ifdef IQ_MATH
	foc_iq_init(&foc);
#else
	foc_init(&foc);
#endif
	f_per_f = (float)period;
	f.per = period; f.irqs = 0; f.late = 0; f.wr_late = 0; f.ovf = 0;
	f.work_sum = 0; f.work_max = 0; f.body_sum = 0; f.body_max = 0; f.body_min = 0xFFFFFFFFu;
	/* read any result left from before, so the first conversion is not an overflow */
	(void)DL_ADC12_getMemResult(ADC12_0_INST, DL_ADC12_MEM_IDX_0);
	DL_ADC12_clearInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED | DL_ADC12_INTERRUPT_OVERFLOW);
	isink = DL_ADC12_getRawInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED);
	NVIC_ClearPendingIRQ(ADC12_0_INST_INT_IRQN);
	NVIC_EnableIRQ(ADC12_0_INST_INT_IRQN);
	DL_Timer_startCounter(PWM_0_INST);
	fom_poll(0xFFFFFFFFu, f_thr, 2u * CPUCLK_FREQ);          /* guard 2 s */
	DL_Timer_stopCounter(PWM_0_INST);
	NVIC_DisableIRQ(ADC12_0_INST_INT_IRQN);
	if (g_load && f.irqs) fom_body(CYC(f.c_in_last, f.c_exit_last));   /* the last interrupt's body */
	uint32_t w = 0;
	if (f.irqs < FOM_N_IRQ) w |= FOM_WHY_SHORT;
	if (f.late) w |= FOM_WHY_LATE;
	if (f.wr_late) w |= FOM_WHY_WRITE;
	if (DL_ADC12_getRawInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_OVERFLOW)) f.ovf++;
	if (f.ovf) w |= FOM_WHY_OVF;
	*why = w;
	return w == 0u;
}

int main(void)
{
	int i;
	SYSCFG_DL_init();
	bench_timer_start();
	r.cpuclk_hz = CPUCLK_FREQ;
	r.variant = VARIANT;

#ifdef IQ_MATH
	/* The same inputs in _iq24 (249 of the 256 pairs are the same numbers as the float build's; the rest
	   differ below 6e-8), the same loops with IQmath, the same error check against double */
	for (i = 0; i < N_ANG; i++) { ang[i] = _IQ(-3.1f + 6.2f * (float)i / N_ANG); vals[i] = _IQ(0.01f + 9.0f * (float)i / N_ANG); }
	TIME_LOOP(r.overhead, isink = ang[i]);
	TIME_LOOP(r.sin, isink = _IQsin(ang[i]));
	TIME_LOOP(r.cos, isink = _IQcos(ang[i]));
	TIME_LOOP(r.atan2, isink = _IQatan2(vals[i], ang[i]));
	TIME_LOOP(r.sqrt, isink = _IQsqrt(vals[i]));
	TIME_LOOP(r.div, isink = _IQdiv(ang[i], vals[i]));
	foc_iq_init(&foc);
	TIME_LOOP(r.foc, foc_iq_step(&foc, _IQmpy(ang[i], _IQ(0.1)), _IQmpy(vals[i], _IQ(0.01)), ang[i]));
	{
		float es = 0, ec = 0, ea = 0, eq = 0, ed = 0, d;
		for (i = 0; i < N_ANG; i++) {
			double a = IQ2D(ang[i]), v = IQ2D(vals[i]), ref = a / v;
			d = (float)fabs(IQ2D(_IQsin(ang[i])) - sin(a)); if (d > es) es = d;
			d = (float)fabs(IQ2D(_IQcos(ang[i])) - cos(a)); if (d > ec) ec = d;
			d = (float)fabs(IQ2D(_IQatan2(vals[i], ang[i])) - atan2(v, a)); if (d > ea) ea = d;
			d = (float)fabs(IQ2D(_IQsqrt(vals[i])) - sqrt(v)); if (d > eq) eq = d;
			/* i = 0 gives -310, outside _iq24 (+-128; IQmath saturates): skipped, as is a zero quotient */
			if (ref != 0.0 && fabs(ref) < 127.99) { d = (float)(fabs(IQ2D(_IQdiv(ang[i], vals[i])) - ref) / fabs(ref)); if (d > ed) ed = d; }
		}
		r.err_sin = es; r.err_cos = ec; r.err_atan2 = ea; r.err_sqrt = eq; r.err_div_rel = ed;
	}
#else
	for (i = 0; i < N_ANG; i++) { ang[i] = -3.1f + 6.2f * (float)i / N_ANG; vals[i] = 0.01f + 9.0f * (float)i / N_ANG; }
	TIME_LOOP(r.overhead, sink = ang[i]);
	TIME_LOOP(r.sin, sink = SINF(ang[i]));
	TIME_LOOP(r.cos, sink = COSF(ang[i]));
	TIME_LOOP(r.atan2, sink = atan2f(vals[i], ang[i]));
	TIME_LOOP(r.sqrt, sink = SQRTF(vals[i]));
	TIME_LOOP(r.div, sink = DIVF(ang[i], vals[i]));
	foc_init(&foc);
	TIME_LOOP(r.foc, foc_step(&foc, ang[i] * 0.1f, vals[i] * 0.01f, ang[i]));
#ifdef HW_MATH
	/* MATHACL alone, fixed point in and out, no float conversion: what the wrappers add on top */
	TIME_LOOP(r.raw_sincos, MATHACL->CTL = MATHACL_CTL_FUNC_SINCOS | (31u << MATHACL_CTL_NUMITER_OFS);
		  MATHACL->OP1 = ((uint32_t)i << 23) | 1u; isink = MATHACL->RES2);
	TIME_LOOP(r.raw_sqrt, MATHACL->CTL = MATHACL_CTL_FUNC_SQRT | (31u << MATHACL_CTL_NUMITER_OFS) | (28u << MATHACL_CTL_SFACTOR_OFS);
		  MATHACL->OP1 = 0x40000000u | ((uint32_t)i << 21); isink = MATHACL->RES1);
	TIME_LOOP(r.raw_div, MATHACL->CTL = MATHACL_CTL_FUNC_DIV | (30u << MATHACL_CTL_QVAL_OFS) | MATHACL_CTL_OPTYPE_SIGNED;
		  MATHACL->OP2 = 0x00C00000u + (uint32_t)i; MATHACL->OP1 = 0x00800000u + ((uint32_t)i << 12); isink = MATHACL->RES1);
#endif

	/* Worst error against the double-precision library (software on this chip, as on the C2000) */
	float es = 0, ec = 0, ea = 0, eq = 0, ed = 0;
	for (i = 0; i < N_ANG; i++) {
		float d; double ref;
		d = fabsf(SINF(ang[i]) - (float)sin((double)ang[i])); if (d > es) es = d;
		d = fabsf(COSF(ang[i]) - (float)cos((double)ang[i])); if (d > ec) ec = d;
		d = fabsf(atan2f(vals[i], ang[i]) - (float)atan2((double)vals[i], (double)ang[i])); if (d > ea) ea = d;
		d = fabsf(SQRTF(vals[i]) - (float)sqrt((double)vals[i])); if (d > eq) eq = d;
		ref = (double)ang[i] / (double)vals[i];
		d = (float)(fabs((double)DIVF(ang[i], vals[i]) - ref) / fabs(ref)); if (d > ed) ed = d;
	}
	r.err_sin = es; r.err_cos = ec; r.err_atan2 = ea; r.err_sqrt = eq; r.err_div_rel = ed;
#endif

	/* Part C */
#ifdef IQ_MATH
	foc_iq_init(&foc);
#else
	foc_init(&foc);
#endif
	r.period = PWM_PERIOD;
	r.entry_min = r.exit_min = r.exit_min_rest = 0xFFFFFFFFu; r.entry_max = r.exit_max = 0;
	DL_Timer_setLoadValue(PWM_0_INST, PWM_PERIOD - 1u);   /* up counting: 0 .. LOAD, then zero */
	DL_Timer_setCaptureCompareValue(PWM_0_INST, PWM_PERIOD / 2u, DL_TIMER_CC_0_INDEX);
	r.load = DL_Timer_getLoadValue(PWM_0_INST);
	SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;  /* no wrap interrupt in Part C */
	DL_Timer_startCounter(PWM_0_INST);
	r.tim_per_100k_cyc = timer_vs_cpu();          /* the ADC interrupt is not enabled yet */
	__disable_irq();
	DL_ADC12_clearInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED | DL_ADC12_INTERRUPT_OVERFLOW);
	isink = DL_ADC12_getRawInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED);
	NVIC_ClearPendingIRQ(ADC12_0_INST_INT_IRQN);
	NVIC_EnableIRQ(ADC12_0_INST_INT_IRQN);
	__enable_irq();
	for (uint32_t guard = 0; r.irqs < N_IRQ; ) {
		if (++guard > 20000000u) { r.timeout = 1; break; }   /* about 2 s with no interrupts */
	}
	NVIC_DisableIRQ(ADC12_0_INST_INT_IRQN);
	DL_Timer_stopCounter(PWM_0_INST);
#ifdef IQ_MATH
	r.last_da = _IQtoF(foc.da);
#else
	r.last_da = foc.da;
#endif
	r.magic = MAGIC;

	/* Figures of merit, after everything above. SysTick has no interrupt from Part C on. */
	{
		volatile uint32_t *b = &fom[FOM_BLK(0)];
		uint32_t why = 0, p;
		fom[FOM_CPU_HZ] = CPUCLK_FREQ;
		fom[FOM_TIMER_HZ] = CPUCLK_FREQ;  /* the PWM timer runs on the CPU clock: tim_per_100k_cyc checks it */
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
		b[FOM_MATH] = 16u + VARIANT;
		g_fom = 1;
		fom_sweep(b, trial, CPUCLK_FREQ / 10000u, 16u, 65535u);   /* 16-bit PWM timer */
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
		g_fom = 0;
		fom[FOM_MAGIC_I] = FOM_MAGIC;
	}
	while (1) { __WFI(); }
}

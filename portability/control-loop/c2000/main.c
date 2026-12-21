/* Control benchmarks on the LAUNCHXL-F2800137, bare metal, code and data in RAM.
   Clock: TI's device.c defaults, 120 MHz from internal oscillator 2.
   Cycles: CPU Timer 1 at SYSCLK, counting down. Results are globals read by the debugger
   after the program halts in bench_done(). No wiring: the ADC reads pin A6, unconnected.
   A: math functions, cycles per call (256 angles, best of 5 passes) and worst error.
   B: one FOC step (foc.c), cycles per step.
   C: control loop. ePWM1 counts up; at zero it starts an ADC conversion; the
      end-of-conversion interrupt reads the ePWM1 counter on entry (trigger to code), reads
      the sample, runs one FOC step, writes ePWM2's compare, reads the counter again
      (trigger to new output). 1,000 interrupts; min, max, mean in ePWM clocks.
   Figures of merit (2026-10-08), after Part C and with it unchanged: a rate sweep (shortest period with
   no missed period in 1,000) and a CPU-load pass at 100 kHz, run by a second interrupt handler fom_isr()
   with the same loop work and the PWM period a runtime value, in the global array fom[] (portability/fom).
   One block, FOM_MATH 16 + variant: 16 C library, 17 TMU (--tmu_support=tmu0). */
#include <math.h>
#include "driverlib.h"
#include "device.h"
#include "foc.h"

#define N_ANG 256
#define N_IRQ 1000
#define PWM_PERIOD 2399           /* 2,400 ePWM clocks per period */

static inline unsigned long cyc(void) { return 0xFFFFFFFFUL - CPUTimer_getTimerCount(CPUTIMER1_BASE); }
#include "fom_c28.h"
#ifdef __TMS320C28XX_TMU__
#define VARIANT 1UL               /* TMU */
#else
#define VARIANT 0UL               /* C library */
#endif

volatile unsigned long r_magic, r_sysclk, r_overhead;
volatile unsigned long r_sin, r_cos, r_atan2, r_sqrt, r_div, r_foc;
volatile float r_err_sin, r_err_cos, r_err_atan2, r_err_sqrt;
volatile unsigned long r_epwm_per_1000_cyc;   /* ePWM clocks per 1,000 CPU cycles */
volatile unsigned int r_entry_min, r_entry_max, r_exit_min, r_exit_max;
volatile unsigned long r_entry_sum, r_exit_sum, r_irqs;
volatile unsigned int r_last_adc;
volatile float sink;

static float ang[N_ANG], vals[N_ANG];
static foc_t foc;

__attribute__((noinline)) void bench_done(void) { for (;;) { __asm(" NOP"); } }

#define TIME_LOOP(result, body) do {                          \
    unsigned long best = 0xFFFFFFFFUL; int pass;              \
    for (pass = 0; pass < 5; pass++) {                        \
        int i; unsigned long t0 = cyc();                      \
        for (i = 0; i < N_ANG; i++) { body; }                 \
        unsigned long t = cyc() - t0;                         \
        if (t < best) best = t;                               \
    }                                                         \
    result = (best * 10UL) / N_ANG; /* tenths of a cycle */   \
} while (0)

#ifdef RAMFUNC_LOOP   /* flash build with the loop copied to RAM, as TI does for control ISRs */
#pragma CODE_SECTION(adc_isr, ".TI.ramfunc")
#endif
__interrupt void adc_isr(void)
{
    unsigned int t_in = EPWM_getTimeBaseCounterValue(EPWM1_BASE);
    unsigned int adc = ADC_readResult(ADCARESULT_BASE, ADC_SOC_NUMBER0);
    float i_a = ((float)adc - 2048.0f) * (1.0f / 2048.0f);
    foc_step(&foc, i_a, -0.5f * i_a, (float)r_irqs * 0.01f);
    EPWM_setCounterCompareValue(EPWM2_BASE, EPWM_COUNTER_COMPARE_A, (unsigned int)(foc.da * PWM_PERIOD));
    unsigned int t_out = EPWM_getTimeBaseCounterValue(EPWM1_BASE);
    if (r_irqs < N_IRQ) {
        if (t_in < r_entry_min) r_entry_min = t_in;
        if (t_in > r_entry_max) r_entry_max = t_in;
        if (t_out < r_exit_min) r_exit_min = t_out;
        if (t_out > r_exit_max) r_exit_max = t_out;
        r_entry_sum += t_in; r_exit_sum += t_out; r_irqs++;
    }
    r_last_adc = adc;
    ADC_clearInterruptStatus(ADCA_BASE, ADC_INT_NUMBER1);
    Interrupt_clearACKGroup(INTERRUPT_ACK_GROUP1);
}

/* The figures-of-merit handler: the same loop work as adc_isr(), with the duty scaled by the trial's
   period register (a runtime value) instead of PWM_PERIOD, stamped by CPU Timer 1, then the checks. */
static volatile float f_tbprd;

#ifdef RAMFUNC_LOOP
#pragma CODE_SECTION(fom_isr, ".TI.ramfunc")
#endif
__interrupt void fom_isr(void)
{
    unsigned long c_in = cyc();
    unsigned int t_in = EPWM_getTimeBaseCounterValue(EPWM1_BASE);
    unsigned int adc = ADC_readResult(ADCARESULT_BASE, ADC_SOC_NUMBER0);
    float i_a = ((float)adc - 2048.0f) * (1.0f / 2048.0f);
    foc_step(&foc, i_a, -0.5f * i_a, (float)fom_st.irqs * 0.01f);
    EPWM_setCounterCompareValue(EPWM2_BASE, EPWM_COUNTER_COMPARE_A, (unsigned int)(foc.da * f_tbprd));
    unsigned long c_wr = cyc();
    ADC_clearInterruptStatus(ADCA_BASE, ADC_INT_NUMBER1);
    Interrupt_clearACKGroup(INTERRUPT_ACK_GROUP1);
    unsigned long c_end = cyc();
    fom_isr_end(c_in, t_in, c_wr, c_end);
}

static void fom_pwm_stop(void)
{
    EPWM_setTimeBaseCounterMode(EPWM1_BASE, EPWM_COUNTER_MODE_STOP_FREEZE);
    EPWM_setTimeBaseCounterMode(EPWM2_BASE, EPWM_COUNTER_MODE_STOP_FREEZE);
}
static void fom_pwm_set(uint32_t p)       /* ePWM1 is the trigger, ePWM2 the PWM output, same period */
{
    EPWM_setPeriodLoadMode(EPWM1_BASE, EPWM_PERIOD_DIRECT_LOAD);
    EPWM_setPeriodLoadMode(EPWM2_BASE, EPWM_PERIOD_DIRECT_LOAD);
    EPWM_setTimeBasePeriod(EPWM1_BASE, (uint16_t)(p - 1UL));
    EPWM_setTimeBasePeriod(EPWM2_BASE, (uint16_t)(p - 1UL));
    EPWM_setTimeBaseCounter(EPWM1_BASE, 0);
    EPWM_setTimeBaseCounter(EPWM2_BASE, 0);
    EPWM_setCounterCompareValue(EPWM2_BASE, EPWM_COUNTER_COMPARE_A, (uint16_t)(p / 2UL));
    f_tbprd = (float)(p - 1UL);
    foc_init(&foc);
}
static void fom_pwm_start(void)           /* both time bases start on the same clock, as in Part C */
{
    SysCtl_disablePeripheral(SYSCTL_PERIPH_CLK_TBCLKSYNC);
    EPWM_setTimeBaseCounterMode(EPWM1_BASE, EPWM_COUNTER_MODE_UP);
    EPWM_setTimeBaseCounterMode(EPWM2_BASE, EPWM_COUNTER_MODE_UP);
    SysCtl_enablePeripheral(SYSCTL_PERIPH_CLK_TBCLKSYNC);
}
static void fom_select(uint16_t k) { (void)k; }

static void init_adc_pwm(void)
{
    SysCtl_disablePeripheral(SYSCTL_PERIPH_CLK_TBCLKSYNC);
    unsigned int b[2] = { EPWM1_BASE, EPWM2_BASE }; int k;
    for (k = 0; k < 2; k++) {
        EPWM_setClockPrescaler(b[k], EPWM_CLOCK_DIVIDER_1, EPWM_HSCLOCK_DIVIDER_1);
        EPWM_setTimeBasePeriod(b[k], PWM_PERIOD);
        EPWM_setTimeBaseCounter(b[k], 0);
        EPWM_setTimeBaseCounterMode(b[k], EPWM_COUNTER_MODE_UP);
    }
    EPWM_setADCTriggerSource(EPWM1_BASE, EPWM_SOC_A, EPWM_SOC_TBCTR_ZERO);
    EPWM_setADCTriggerEventPrescale(EPWM1_BASE, EPWM_SOC_A, 1);
    EPWM_enableADCTrigger(EPWM1_BASE, EPWM_SOC_A);

    GPIO_setAnalogMode(228, GPIO_ANALOG_ENABLED);             /* pin A6, as TI's demo */
    ADC_setVREF(ADCA_BASE, ADC_REFERENCE_INTERNAL, ADC_REFERENCE_3_3V);
    ADC_setPrescaler(ADCA_BASE, ADC_CLK_DIV_2_0);             /* TI's adc_ex2_soc_epwm */
#ifdef EARLY_INT   /* interrupt at the end of the sample window (TI calls it early interrupt) */
    ADC_setInterruptPulseMode(ADCA_BASE, ADC_PULSE_END_OF_ACQ_WIN);
#else
    ADC_setInterruptPulseMode(ADCA_BASE, ADC_PULSE_END_OF_CONV);
#endif
    ADC_enableConverter(ADCA_BASE);
    DEVICE_DELAY_US(1000);
    ADC_setupSOC(ADCA_BASE, ADC_SOC_NUMBER0, ADC_TRIGGER_EPWM1_SOCA, ADC_CH_ADCIN6, 9);
    ADC_setInterruptSource(ADCA_BASE, ADC_INT_NUMBER1, ADC_SOC_NUMBER0);
    ADC_enableInterrupt(ADCA_BASE, ADC_INT_NUMBER1);
    ADC_clearInterruptStatus(ADCA_BASE, ADC_INT_NUMBER1);
    Interrupt_register(INT_ADCA1, &adc_isr);
    Interrupt_enable(INT_ADCA1);
}

void main(void)
{
    int i;
    Device_init();
    Interrupt_initModule();
    Interrupt_initVectorTable();
    r_sysclk = SysCtl_getClock(DEVICE_OSCSRC_FREQ);
    CPUTimer_stopTimer(CPUTIMER1_BASE);
    CPUTimer_setPeriod(CPUTIMER1_BASE, 0xFFFFFFFFUL);
    CPUTimer_setPreScaler(CPUTIMER1_BASE, 0);
    CPUTimer_reloadTimerCounter(CPUTIMER1_BASE);
    CPUTimer_startTimer(CPUTIMER1_BASE);

    for (i = 0; i < N_ANG; i++) { ang[i] = -3.1f + 6.2f * (float)i / N_ANG; vals[i] = 0.01f + 9.0f * (float)i / N_ANG; }
    TIME_LOOP(r_overhead, sink = ang[i]);
    TIME_LOOP(r_sin, sink = sinf(ang[i]));
    TIME_LOOP(r_cos, sink = cosf(ang[i]));
    TIME_LOOP(r_atan2, sink = atan2f(vals[i], ang[i]));
    TIME_LOOP(r_sqrt, sink = sqrtf(vals[i]));
    TIME_LOOP(r_div, sink = ang[i] / vals[i]);
    foc_init(&foc);
    TIME_LOOP(r_foc, foc_step(&foc, ang[i] * 0.1f, vals[i] * 0.01f, ang[i]));

    /* Worst error against the double-precision library (software on this chip) */
    float es = 0, ec = 0, ea = 0, eq = 0;
    for (i = 0; i < N_ANG; i++) {
        float d;
        d = fabsf(sinf(ang[i]) - (float)sin((double)ang[i])); if (d > es) es = d;
        d = fabsf(cosf(ang[i]) - (float)cos((double)ang[i])); if (d > ec) ec = d;
        d = fabsf(atan2f(vals[i], ang[i]) - (float)atan2((double)vals[i], (double)ang[i])); if (d > ea) ea = d;
        d = fabsf(sqrtf(vals[i]) - (float)sqrt((double)vals[i])); if (d > eq) eq = d;
    }
    r_err_sin = es; r_err_cos = ec; r_err_atan2 = ea; r_err_sqrt = eq;

    /* Part C */
    foc_init(&foc);
    r_entry_min = r_exit_min = 0xFFFF; r_entry_max = r_exit_max = 0;
    init_adc_pwm();
    EINT; ERTM;
    unsigned long c0 = cyc();
    SysCtl_enablePeripheral(SYSCTL_PERIPH_CLK_TBCLKSYNC);
    unsigned int p0 = EPWM_getTimeBaseCounterValue(EPWM1_BASE);
    while (cyc() - c0 < 1000UL) { }
    unsigned int p1 = EPWM_getTimeBaseCounterValue(EPWM1_BASE);
    r_epwm_per_1000_cyc = (p1 >= p0) ? (p1 - p0) : (p1 + PWM_PERIOD + 1 - p0);
    while (r_irqs < N_IRQ) { }
    DINT;
    r_magic = 0xC0DE0002UL;
    fom_all(1, 16UL + VARIANT);    /* FOM_MAGIC last */
    bench_done();
}

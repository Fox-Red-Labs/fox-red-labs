/*
 * Oscillator check for the LP-MSPM0C1104, plain C, no RTOS and no UART.
 * Three counters run side by side and a snapshot of all of them is kept in RAM for the host to read over SWD:
 *   lf    TIMG14 clocked from LFCLK (the timer and the clock source Embassy's time driver uses), 16 bit plus
 *         an overflow count in the interrupt handler
 *   bus   TIMG8 clocked from BUSCLK (MCLK, from SYSOSC), the same scheme
 *   fcc   the frequency clock counter: SYSOSC cycles counted over 32 rising edges of LFCLK, summed
 * SysTick is also started (reload 0xFFFFFF, MCLK) and its VAL and CTRL are in the snapshot, to see whether the
 * C1104 has a working one (TRM SLAU893C section 3.4.2 says it does).
 * The snapshot is written continuously (about every millisecond, after each FCC measurement) with a
 * sequence number before and after, so the host can tell a torn read.
 * SYSCFG_DL_init() comes from TI's sysctl_frequency_clock_counter example configuration (SYSOSC 24 MHz,
 * FCC set up for SYSOSC against LFCLK, SYSOSC on the CLK_OUT pin PA18).
 */
#include "ti_msp_dl_config.h"

volatile struct {
    uint32_t magic;       /* 0xC1104FCC when running */
    uint32_t seq_a;       /* incremented before the fields are written */
    uint32_t lf;          /* LFCLK cycles since start */
    uint32_t bus;         /* BUSCLK cycles since start */
    uint32_t fcc_sum_lo, fcc_sum_hi;  /* sum of FCC readings */
    uint32_t fcc_n;       /* number of FCC readings */
    uint32_t fcc_last;
    uint32_t clkstatus;   /* SYSCTL CLKSTATUS */
    uint32_t st_val;      /* SysTick->VAL, 24-bit down counter on MCLK, read in the same critical section as bus */
    uint32_t st_ctrl;     /* SysTick->CTRL as read back */
    uint32_t seq_b;       /* equals seq_a when the fields belong together */
} snap;

static volatile uint32_t lf_ov, bus_ov;

void TIMG14_IRQHandler(void) { if (DL_TimerG_getPendingInterrupt(TIMG14) == DL_TIMER_IIDX_ZERO) lf_ov++; }
void TIMG8_IRQHandler(void)  { if (DL_TimerG_getPendingInterrupt(TIMG8) == DL_TIMER_IIDX_ZERO) bus_ov++; }

static void timer_start(GPTIMER_Regs *t, DL_TIMER_CLOCK src, IRQn_Type irq)
{
    DL_TimerG_ClockConfig ccfg = {.clockSel = src, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0};
    DL_TimerG_TimerConfig tcfg = {.period = 0xFFFF, .timerMode = DL_TIMER_TIMER_MODE_PERIODIC_UP, .startTimer = DL_TIMER_STOP};
    DL_TimerG_reset(t);
    DL_TimerG_enablePower(t);
    delay_cycles(32);
    DL_TimerG_setClockConfig(t, &ccfg);
    DL_TimerG_initTimerMode(t, &tcfg);
    DL_TimerG_enableInterrupt(t, DL_TIMERG_INTERRUPT_ZERO_EVENT);
    NVIC_EnableIRQ(irq);
}

int main(void)
{
    SYSCFG_DL_init();
    DL_SYSCTL_setFCCPeriods(DL_SYSCTL_FCC_TRIG_CNT_32);
    timer_start(TIMG14, DL_TIMER_CLOCK_LFCLK, TIMG14_INT_IRQn);
    timer_start(TIMG8, DL_TIMER_CLOCK_BUSCLK, TIMG8_INT_IRQn);
    SysTick->LOAD = 0xFFFFFFu; SysTick->VAL = 0; SysTick->CTRL = 5u;  /* MCLK, no interrupt, enabled */
    uint64_t sum = 0; uint32_t n = 0;
    __disable_irq();
    DL_TimerG_startCounter(TIMG14);
    DL_TimerG_startCounter(TIMG8);
    __enable_irq();
    snap.magic = 0xC1104FCCu;
    while (1) {
        DL_SYSCTL_startFCC();
        while (!DL_SYSCTL_isFCCDone()) ;
        uint32_t f = DL_SYSCTL_readFCC();
        sum += f; n++;
        __disable_irq();
        uint32_t lf = (lf_ov << 16) | (TIMG14->COUNTERREGS.CTR & 0xFFFFu);
        uint32_t bus = (bus_ov << 16) | (TIMG8->COUNTERREGS.CTR & 0xFFFFu);
        /* an overflow that is pending but not yet counted: counter just wrapped */
        if (DL_TimerG_getRawInterruptStatus(TIMG14, DL_TIMERG_INTERRUPT_ZERO_EVENT) && (TIMG14->COUNTERREGS.CTR & 0xFFFFu) < 0x8000u) lf += 0x10000u;
        if (DL_TimerG_getRawInterruptStatus(TIMG8, DL_TIMERG_INTERRUPT_ZERO_EVENT) && (TIMG8->COUNTERREGS.CTR & 0xFFFFu) < 0x8000u) bus += 0x10000u;
        uint32_t stv = SysTick->VAL, stc = SysTick->CTRL;
        snap.seq_a++;
        snap.lf = lf; snap.bus = bus;
        snap.fcc_sum_lo = (uint32_t) sum; snap.fcc_sum_hi = (uint32_t) (sum >> 32);
        snap.fcc_n = n; snap.fcc_last = f; snap.clkstatus = SYSCTL->SOCLOCK.CLKSTATUS;
        snap.st_val = stv; snap.st_ctrl = stc;
        snap.seq_b = snap.seq_a;
        __enable_irq();
    }
}

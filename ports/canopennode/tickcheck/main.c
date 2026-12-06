/*
 * Clock check for the LP-MSPM0G3519. Prints one line every 500 ms with three clocks counted against the 32.768 kHz crystal (LFXT)
 * by the chip's frequency clock counter (FCC), plus the board's own time from the SysTick (SYSOSC) and from a timer on LFCLK:
 *   T k=<n> sys_us=<SysTick time> lf=<LFCLK ticks> bs=<bus clock / 256 ticks> fs=<SYSOSC counts> fh=<HFCLK counts> fm=<MCLK counts>
 *   fs8 fh8=<the same over 8 LFCLK periods, to separate the counter's fixed offset from the frequency> fcl=<0|1> hf=<0|1>
 * Each FCC count is the number of source clock cycles in 32 LFCLK periods (about 0.977 ms): 31250 for 32 MHz, 39063 for 40 MHz.
 * Commands on the console: fcl ext (frequency correction loop with the board's ROSC resistor), fcl int (internal resistor),
 * reboot (boot reset, which clears the loop), nofcc / fcc (stop or restart the counter measurements; the timers keep running), ping.
 */
#include <stdarg.h>
#include <string.h>
#include "ti_msp_dl_config.h"

static volatile uint32_t gMs;
void SysTick_Handler(void) { (void)SysTick->CTRL; gMs++; }
static uint32_t sysUs(void) {
    uint32_t pm = __get_PRIMASK();
    __disable_irq();
    uint32_t ms = gMs, v = SysTick->VAL;
    if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) { ms++; v = SysTick->VAL; }
    if (pm == 0U) __enable_irq();
    return ms * 1000U + (31999U - v) / 32U;
}

#define RXQ 128U
static volatile uint8_t rxq[RXQ];
static volatile uint32_t rxh, rxt;
void UART_0_INST_IRQHandler(void) {
    if (DL_UART_Main_getPendingInterrupt(UART_0_INST) == DL_UART_MAIN_IIDX_RX) {
        while (!DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) {
            uint8_t c = DL_UART_Main_receiveData(UART_0_INST);
            uint32_t n = (rxh + 1U) % RXQ;
            if (n != rxt) { rxq[rxh] = c; rxh = n; }
        }
    }
}
static void putc_(char c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)c); }
static void puts_(const char* s) { while (*s) putc_(*s++); }
static void putu(uint32_t v) { char b[11]; unsigned n = 0; do { b[n++] = (char)('0' + v % 10U); v /= 10U; } while (v); while (n) putc_(b[--n]); }

/* 16-bit timer on LFCLK, unwrapped in software; read twice because it crosses a clock domain */
static uint32_t lfAcc, lfLast;
static uint32_t lfRead(void) {
    uint32_t a, b;
    do { a = DL_TimerG_getTimerCount(TIMG0); b = DL_TimerG_getTimerCount(TIMG0); } while (a != b);
    lfAcc += (lfLast - a) & 0xFFFFU; lfLast = a; /* the timer counts down */
    return lfAcc;
}
static uint32_t bsAcc, bsLast;
static uint32_t bsRead(void) {
    uint32_t a, b;
    do { a = DL_TimerG_getTimerCount(TIMG8); b = DL_TimerG_getTimerCount(TIMG8); } while (a != b);
    bsAcc += (bsLast - a) & 0xFFFFU; bsLast = a;
    return bsAcc;
}
static uint32_t fccN(DL_SYSCTL_FCC_CLOCK_SOURCE src, DL_SYSCTL_FCC_TRIG_CNT n) {
    DL_SYSCTL_configFCC(DL_SYSCTL_FCC_TRIG_TYPE_RISE_RISE, DL_SYSCTL_FCC_TRIG_SOURCE_LFCLK, src);
    DL_SYSCTL_setFCCPeriods(n);
    DL_SYSCTL_startFCC();
    while (!DL_SYSCTL_isFCCDone()) {}
    return DL_SYSCTL_readFCC();
}
#define fcc(src) fccN(src, DL_SYSCTL_FCC_TRIG_CNT_32)
static uint32_t fclOn(void) { return (SYSCTL->SOCLOCK.CLKSTATUS & SYSCTL_CLKSTATUS_FCLMODE_MASK) ? 1U : 0U; }
static uint32_t hfOk(void) { return (SYSCTL->SOCLOCK.CLKSTATUS & SYSCTL_CLKSTATUS_HFCLKGOOD_MASK) ? 1U : 0U; }

static uint32_t noFcc;
static void command(const char* l) {
    if (!strncmp(l, "ping", 4)) { puts_("PONG\n"); }
    else if (!strncmp(l, "fcl ext", 7)) {
        SYSCTL->SOCLOCK.SYSOSCFCLCTL = SYSCTL_SYSOSCFCLCTL_KEY_VALUE | SYSCTL_SYSOSCFCLCTL_SETUSEFCL_TRUE | SYSCTL_SYSOSCFCLCTL_SETUSEEXRES_TRUE;
        puts_("FCL ext requested\n");
    } else if (!strncmp(l, "fcl int", 7)) {
        SYSCTL->SOCLOCK.SYSOSCFCLCTL = SYSCTL_SYSOSCFCLCTL_KEY_VALUE | SYSCTL_SYSOSCFCLCTL_SETUSEFCL_TRUE;
        puts_("FCL int requested\n");
    } else if (!strncmp(l, "reboot", 6)) { puts_("REBOOT\n"); DL_SYSCTL_resetDevice(DL_SYSCTL_RESET_BOOT); }
}
int main(void) {
    SYSCFG_DL_init();
    DL_TimerG_reset(TIMG0);
    DL_TimerG_enablePower(TIMG0);
    delay_cycles(POWER_STARTUP_DELAY);
    static const DL_TimerG_ClockConfig cc = {.clockSel = DL_TIMER_CLOCK_LFCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0U};
    DL_TimerG_setClockConfig(TIMG0, (DL_TimerG_ClockConfig*)&cc);
    static const DL_TimerG_TimerConfig tc = {.timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = 0xFFFFU, .startTimer = DL_TIMER_START};
    DL_TimerG_initTimerMode(TIMG0, (DL_TimerG_TimerConfig*)&tc);
    DL_TimerG_enableClock(TIMG0);
    DL_TimerG_reset(TIMG8);
    DL_TimerG_enablePower(TIMG8);
    delay_cycles(POWER_STARTUP_DELAY);
    static const DL_TimerG_ClockConfig cb = {.clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 255U};
    DL_TimerG_setClockConfig(TIMG8, (DL_TimerG_ClockConfig*)&cb);
    DL_TimerG_initTimerMode(TIMG8, (DL_TimerG_TimerConfig*)&tc);
    DL_TimerG_enableClock(TIMG8);
    SysTick_Config(32000U);
    NVIC_EnableIRQ(UART_0_INST_INT_IRQN);
    puts_("\nTICKCHECK ready\n");
    uint32_t k = 0, next = 500U, pollAt = 100U;
    lfLast = DL_TimerG_getTimerCount(TIMG0); bsLast = DL_TimerG_getTimerCount(TIMG8);
    static char line[40]; uint32_t n = 0;
    for (;;) {
        while (rxt != rxh) {
            char c = (char)rxq[rxt]; rxt = (rxt + 1U) % RXQ;
            if (c == '\n') { line[n] = 0; n = 0; command(line); } else if (c != '\r' && n < sizeof line - 1U) line[n++] = c;
        }
        if ((int32_t)(gMs - pollAt) >= 0) { pollAt += 100U; (void)lfRead(); (void)bsRead(); }
        if ((int32_t)(gMs - next) < 0) continue;
        next += 500U;
        uint32_t us = sysUs(), lf = lfRead(), bs = bsRead();
        uint32_t fs = 0, fh = 0, fm = 0, fs8 = 0, fh8 = 0;
        if (!noFcc) {
        fs = fcc(DL_SYSCTL_FCC_CLOCK_SOURCE_SYSOSC); fh = fcc(DL_SYSCTL_FCC_CLOCK_SOURCE_HFCLK); fm = fcc(DL_SYSCTL_FCC_CLOCK_SOURCE_MCLK);
        fs8 = fccN(DL_SYSCTL_FCC_CLOCK_SOURCE_SYSOSC, DL_SYSCTL_FCC_TRIG_CNT_08); fh8 = fccN(DL_SYSCTL_FCC_CLOCK_SOURCE_HFCLK, DL_SYSCTL_FCC_TRIG_CNT_08);
        }
        puts_("T k="); putu(k++); puts_(" sys_us="); putu(us); puts_(" lf="); putu(lf); puts_(" bs="); putu(bs);
        puts_(" fs="); putu(fs); puts_(" fh="); putu(fh); puts_(" fm="); putu(fm);
        puts_(" fs8="); putu(fs8); puts_(" fh8="); putu(fh8);
        puts_(" fcl="); putu(fclOn()); puts_(" hf="); putu(hfOk()); putc_('\n');
        (void)lfRead();
    }
}

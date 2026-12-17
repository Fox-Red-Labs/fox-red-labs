/* SPDX-License-Identifier: BSD-3-Clause */
/* Streaming-scope example for the LAUNCHXL-F2800137.
 *
 * A 50 kHz ePWM1 interrupt makes known signals in software and calls scope_sample() once per interrupt.
 * The main loop calls scope_drain(); the bytes leave on SCI-A (GPIO29 TX, GPIO28 RX: the probe's serial port).
 * A 7-byte command from the host (0x5A op a_lo a_hi b_lo b_hi sum) starts, stops and queries the stream:
 *   'S' a = decimation, b = channels: free run          'A' a = decimation, b = channels: triggered capture (sine, rising through 0)
 *   'X' stop                                            'P' a = ePWM period register (interrupt rate = 120 MHz / (a + 1))
 *   'Z' clear the cost counters                         'Q' reply with the counters as a user frame
 * Channels in the order the library gets them (first b of them are used):
 *   0 ramp16 (u16, +1 per interrupt)  1 sine (s16, 500 Hz at 50 kHz)  2 square (s16)  3 ramp32 (u32, +1 per interrupt)
 *   4 sine x3 (s16)  5 triangle (s16)  6 ramp32 x3 (u32)  7 sine (f32)
 */
#include "driverlib.h"
#include "device.h"
#include "scope.h"

#ifndef SCI_BAUD
#define SCI_BAUD 921600UL
#endif
#define ISR_TBPRD   (DEVICE_SYSCLK_FREQ / 50000UL - 1UL)     /* 2399 at 120 MHz: 50 kHz */
#define RING_WORDS  8192u
#define TX_WORDS    256u

/* signals */
static volatile uint16_t ramp16 = 0;
static volatile int16_t  sine16 = 0, square16 = 0, sine3_16 = 0, tri16 = 0;
static volatile uint32_t ramp32 = 0, ramp32x3 = 0;
static volatile float    sinef = 0.0f;
static uint16_t phase = 0;           /* 65536 counts per period; 655 per interrupt = 500 Hz at 50 kHz */
#define PH_STEP 655u

static scope_t sc;
static uint16_t ring[RING_WORDS];
static uint16_t txbuf[TX_WORDS];

/* cost counters, in SYSCLK counts of CPU timer 2 (counts down) */
typedef struct { uint32_t n, sum, min, max; } cost_t;
static volatile cost_t c_store, c_skip;         /* scope_sample() when it stored a sample / when it did not */
static volatile uint32_t base_min = 0xFFFFFFFFUL;  /* two back-to-back timer reads: the cost of timing itself */
static volatile uint32_t isr_n = 0, isr_sum = 0, isr_max = 0, drop_seen = 0;
static volatile uint32_t t_clear = 0;               /* timer 2 value when the counters were cleared */

static void cost_reset(void)
{
    uint16_t sv = scope_cs_enter();
    c_store.n = 0; c_store.sum = 0; c_store.min = 0xFFFFFFFFUL; c_store.max = 0;
    c_skip.n = 0;  c_skip.sum = 0;  c_skip.min = 0xFFFFFFFFUL;  c_skip.max = 0;
    base_min = 0xFFFFFFFFUL; isr_n = 0; isr_sum = 0; isr_max = 0;
    t_clear = HWREG(CPUTIMER2_BASE + CPUTIMER_O_TIM);
    scope_cs_exit(sv);
}

static inline void cost_add(volatile cost_t *c, uint32_t d)
{
    c->n++; c->sum += d; if (d < c->min) c->min = d; if (d > c->max) c->max = d;
}

__interrupt void scopeISR(void)
{
    uint32_t t0 = HWREG(CPUTIMER2_BASE + CPUTIMER_O_TIM), ta, tb, tc, td, d;
    uint16_t w0, d0, st0;
    float s;

    ramp16++; ramp32++; ramp32x3 += 3UL;
    phase = (uint16_t)(phase + PH_STEP);
    s = __sinpuf32((float)phase * (1.0f / 65536.0f));
    sinef = s;
    sine16 = (int16_t)(20000.0f * s);
    sine3_16 = (int16_t)(20000.0f * __sinpuf32((float)(uint16_t)(phase * 3u) * (1.0f / 65536.0f)));
    square16 = (phase & 0x8000u) ? (int16_t)-1000 : (int16_t)1000;
    tri16 = (phase < 0x8000u) ? (int16_t)((int16_t)(phase >> 1) - 8192) : (int16_t)(24575 - (int16_t)(phase >> 1));

    tc = HWREG(CPUTIMER2_BASE + CPUTIMER_O_TIM); td = HWREG(CPUTIMER2_BASE + CPUTIMER_O_TIM);
    d = tc - td; if (d < base_min) base_min = d;

    w0 = sc.w; d0 = sc.drops; st0 = sc.state;
    ta = HWREG(CPUTIMER2_BASE + CPUTIMER_O_TIM);
    scope_sample(&sc);
    tb = HWREG(CPUTIMER2_BASE + CPUTIMER_O_TIM);
    d = ta - tb;
    if (st0 == SCOPE_RUN || st0 == SCOPE_ARMED || st0 == SCOPE_POST) {     /* calls that do work; IDLE and DONE return at once and are not counted */
        if (sc.w != w0) cost_add(&c_store, d);                              /* stored a sample */
        else if (sc.drops == d0) cost_add(&c_skip, d);                      /* only counted the decimation (a call that found the ring full is left out) */
    }

    EPWM_clearEventTriggerInterruptFlag(EPWM1_BASE);
    Interrupt_clearACKGroup(INTERRUPT_ACK_GROUP3);
    d = t0 - HWREG(CPUTIMER2_BASE + CPUTIMER_O_TIM);
    isr_n++; isr_sum += d; if (d > isr_max) isr_max = d;
}

/* ---- the two functions the library asks for ---- */
uint16_t scope_uart_write(const uint16_t *bytes, uint16_t n)
{
    uint16_t k = 0;
    while (k < n && SCI_getTxFIFOStatus(SCIA_BASE) < SCI_FIFO_TX16) { SCI_writeCharNonBlocking(SCIA_BASE, bytes[k]); k++; }
    return k;
}
uint16_t scope_cs_enter(void) { return Interrupt_disableGlobal() ? 1u : 0u; }
void scope_cs_exit(uint16_t saved) { if (!saved) Interrupt_enableGlobal(); }

/* ---- channels and commands ---- */
static void make_scope(uint16_t nch)
{
    uint16_t seq = sc.seq; uint32_t fs = sc.frames_sent;
    scope_init(&sc, ring, RING_WORDS, txbuf, TX_WORDS);
    sc.seq = seq; sc.frames_sent = fs;
    if (nch > 0) scope_add(&sc, &ramp16, SCOPE_T_U16);
    if (nch > 1) scope_add(&sc, &sine16, SCOPE_T_S16);
    if (nch > 2) scope_add(&sc, &square16, SCOPE_T_S16);
    if (nch > 3) scope_add(&sc, &ramp32, SCOPE_T_U32);
    if (nch > 4) scope_add(&sc, &sine3_16, SCOPE_T_S16);
    if (nch > 5) scope_add(&sc, &tri16, SCOPE_T_S16);
    if (nch > 6) scope_add(&sc, &ramp32x3, SCOPE_T_U32);
    if (nch > 7) scope_add(&sc, &sinef, SCOPE_T_F32);
}

static uint16_t rep[32]; static uint16_t rep_n = 0;     /* queued reply words for the 'Q' command */

static void do_command(uint16_t op, uint16_t a, uint16_t b)
{
    if (op == 'S' || op == 'A') {
        scope_stop(&sc);
        while (scope_drain(&sc)) { }
        if (b < 1u) b = 1u; if (b > SCOPE_MAX_CH) b = SCOPE_MAX_CH;
        make_scope(b);
        if (op == 'S') scope_start(&sc, a);
        else scope_arm_i32(&sc, a, 1u, 0L, SCOPE_EDGE_RISING, 64u, 192u, 1u);
    } else if (op == 'X') {
        scope_stop(&sc);
    } else if (op == 'P') {
        EPWM_setTimeBasePeriod(EPWM1_BASE, a);
    } else if (op == 'Z') {
        cost_reset();
    } else if (op == 'Q') {
        uint16_t sv = scope_cs_enter(); uint32_t now = HWREG(CPUTIMER2_BASE + CPUTIMER_O_TIM);
        uint16_t i = 0;
        #define W32(v) do { rep[i++] = (uint16_t)((v) & 0xFFFFu); rep[i++] = (uint16_t)((uint32_t)(v) >> 16); } while (0)
        W32(c_store.n); W32(c_store.sum); W32(c_store.min); W32(c_store.max);
        W32(c_skip.n);  W32(c_skip.sum);  W32(c_skip.min);  W32(c_skip.max);
        W32(base_min); W32(isr_n); W32(isr_sum); W32(isr_max); W32(t_clear - now);
        rep[i++] = sc.drops; rep[i++] = sc.state; rep[i++] = (uint16_t)sc.frames_sent;
        rep_n = i;
        scope_cs_exit(sv);
    }
}

static uint16_t cmd[7]; static uint16_t cmd_n = 0;
static void poll_rx(void)
{
    while (SCI_getRxFIFOStatus(SCIA_BASE) != SCI_FIFO_RX0) {
        uint16_t ch = SCI_readCharNonBlocking(SCIA_BASE) & 0xFFu;
        if (cmd_n == 0u) { if (ch == 0x5Au) cmd[cmd_n++] = ch; }
        else {
            cmd[cmd_n++] = ch;
            if (cmd_n == 7u) {
                uint16_t i, sum = 0; for (i = 0; i < 6u; i++) sum += cmd[i];
                if ((sum & 0xFFu) == cmd[6]) do_command(cmd[1], (uint16_t)(cmd[2] | (cmd[3] << 8)), (uint16_t)(cmd[4] | (cmd[5] << 8)));
                cmd_n = 0;
            }
        }
    }
    if (SCI_getRxStatus(SCIA_BASE) & SCI_RXSTATUS_ERROR) { SCI_performSoftwareReset(SCIA_BASE); cmd_n = 0; }
}

int main(void)
{
    Device_init();
    Device_initGPIO();
    GPIO_setPinConfig(GPIO_28_SCIA_RX);
    GPIO_setPinConfig(GPIO_29_SCIA_TX);
    GPIO_setDirectionMode(28, GPIO_DIR_MODE_IN);
    GPIO_setDirectionMode(29, GPIO_DIR_MODE_OUT);
    SCI_performSoftwareReset(SCIA_BASE);
    SCI_setConfig(SCIA_BASE, DEVICE_LSPCLK_FREQ, SCI_BAUD, (SCI_CONFIG_WLEN_8 | SCI_CONFIG_STOP_ONE | SCI_CONFIG_PAR_NONE));
    SCI_enableFIFO(SCIA_BASE);
    SCI_resetRxFIFO(SCIA_BASE);
    SCI_resetTxFIFO(SCIA_BASE);
    SCI_enableModule(SCIA_BASE);
    SCI_resetChannels(SCIA_BASE);

    make_scope(1);
    cost_reset();

    Interrupt_initModule();
    Interrupt_initVectorTable();
    Interrupt_register(INT_EPWM1, &scopeISR);

    CPUTimer_stopTimer(CPUTIMER2_BASE);
    CPUTimer_setPeriod(CPUTIMER2_BASE, 0xFFFFFFFFUL); CPUTimer_setPreScaler(CPUTIMER2_BASE, 0);
    CPUTimer_reloadTimerCounter(CPUTIMER2_BASE);
    CPUTimer_setEmulationMode(CPUTIMER2_BASE, CPUTIMER_EMULATIONMODE_RUNFREE);
    CPUTimer_startTimer(CPUTIMER2_BASE);

    SysCtl_disablePeripheral(SYSCTL_PERIPH_CLK_TBCLKSYNC);
    EPWM_setClockPrescaler(EPWM1_BASE, EPWM_CLOCK_DIVIDER_1, EPWM_HSCLOCK_DIVIDER_1);
    EPWM_setTimeBasePeriod(EPWM1_BASE, (uint16_t)ISR_TBPRD);
    EPWM_setTimeBaseCounter(EPWM1_BASE, 0);
    EPWM_setTimeBaseCounterMode(EPWM1_BASE, EPWM_COUNTER_MODE_UP);
    EPWM_setInterruptSource(EPWM1_BASE, EPWM_INT_TBCTR_ZERO);
    EPWM_setInterruptEventCount(EPWM1_BASE, 1);
    EPWM_enableInterrupt(EPWM1_BASE);
    Interrupt_enable(INT_EPWM1);
    SysCtl_enablePeripheral(SYSCTL_PERIPH_CLK_TBCLKSYNC);
    EINT; ERTM;

    for (;;) {
        poll_rx();
        scope_drain(&sc);
        if (rep_n != 0u && scope_send_user(&sc, rep, rep_n)) rep_n = 0;
    }
}

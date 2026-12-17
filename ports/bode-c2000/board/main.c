/* Simulated buck converter closed with a PI compensator, run in a 20 kHz timer interrupt on the LAUNCHXL-F2800137,
 * with a frequency-response measurement and a live data stream over SCI-A (GPIO28 RX, GPIO29 TX: the probe's serial port, 115200 8N1).
 *
 * Loop (per interrupt, k = sample index):  y[k] = x1[k];  e = -y;  u = KP e + I;  I += KI_TS e;  c = c + A_LP (u - c);
 *                                          d = c + inj[k];  x[k+1] = Ad x[k] + Bd d      (inj = amp sin(2 pi m k / N), N = 2000)
 * Measurement of one frequency (command 'P'): SETTLE_N samples of injection, then MEAS_N samples in which d, c and y are correlated with
 * cos and sin of the injection phase (a single-bin DFT over whole periods). The host turns the six sums into plant gain y/d and open loop -c/d.
 */
#include <string.h>
#include "driverlib.h"
#include "device.h"
#include "loop_coeffs.h"

#define N_BIN      2000u        /* samples per DFT window and phase table: frequency = m * LOOP_FS_HZ / N_BIN = m * 10 Hz */
#define SETTLE_N   2000u
#define MEAS_N     2000u
#define RING_N     1024u        /* stream ring, in bytes (one byte per 16-bit word on the C28x) */
#define TIMER_RELOAD (DEVICE_SYSCLK_FREQ / 20000UL - 1UL)
#define TWO_PI_INV_N (1.0f / (float)N_BIN)

enum { ST_IDLE = 0, ST_SETTLE, ST_MEAS, ST_DONE };

/* loop state (written by the interrupt) */
static float x0 = 0.0f, x1 = 0.0f, integ = 0.0f, clp = 0.0f;
static volatile float inj_amp = 0.0f;
static volatile uint16_t inj_m = 0, phase = 0;
static volatile uint16_t pt_state = ST_IDLE;
static uint16_t pt_count = 0;
static volatile float acc[6];          /* d cos, d sin, c cos, c sin, y cos, y sin */
static volatile uint16_t pt_m = 0;
static volatile uint16_t loop_on = 1;

/* stream */
static volatile uint16_t stream_dec = 0;     /* 0 = off */
static uint16_t stream_cnt = 0;
static volatile uint16_t seq = 0;
static volatile uint32_t dropped = 0;
static volatile uint16_t ring[RING_N];
static volatile uint16_t rhead = 0, rtail = 0;

/* interrupt time on the chip's own timer 2 (SYSCLK counts) */
static volatile uint32_t isr_sum = 0, isr_max = 0, isr_cnt = 0, isr_over = 0;   /* isr_over: interrupts longer than 250 counts */
static volatile uint32_t main_passes = 0;

static union { float f; uint32_t u; } cv;

static inline int16_t sat16(float v) { if (v > 32767.0f) return 32767; if (v < -32768.0f) return -32768; return (int16_t)v; }

static inline void ring_put(uint16_t b) { ring[rhead] = b; rhead = (rhead + 1u) & (RING_N - 1u); }

__interrupt void ctrlISR(void)
{
    uint32_t t0 = HWREG(CPUTIMER2_BASE + CPUTIMER_O_TIM);
    float y = x1, e = -y, u = KP * e + integ, c, d, inj = 0.0f, sn = 0.0f, cs = 1.0f;
    integ += KI_TS * e;
    clp += A_LP * (u - clp);
    c = clp;
    if (pt_state != ST_IDLE || inj_amp != 0.0f) {
        float turns = (float)phase * TWO_PI_INV_N;
        sn = __sinpuf32(turns); cs = __cospuf32(turns);
        inj = inj_amp * sn;
    }
    d = c + inj;
    { float n0 = AD00 * x0 + AD01 * x1 + BD0 * d, n1 = AD10 * x0 + AD11 * x1 + BD1 * d; x0 = n0; x1 = n1; }
    if (pt_state == ST_MEAS) {
        acc[0] += d * cs; acc[1] += d * sn; acc[2] += c * cs; acc[3] += c * sn; acc[4] += y * cs; acc[5] += y * sn;
    }
    if (pt_state != ST_IDLE || inj_amp != 0.0f) { phase += inj_m; if (phase >= N_BIN) phase -= N_BIN; }
    if (pt_state == ST_SETTLE) { if (++pt_count >= SETTLE_N) { pt_count = 0; pt_state = ST_MEAS; } }
    else if (pt_state == ST_MEAS) { if (++pt_count >= MEAS_N) { pt_count = 0; inj_amp = 0.0f; pt_state = ST_DONE; } }
    if (stream_dec != 0u && ++stream_cnt >= stream_dec) {
        uint16_t free_b = (uint16_t)((rtail - rhead - 1u) & (RING_N - 1u));
        int16_t a = sat16(y * 10000.0f), b = sat16(d * 100000.0f);   /* y in 0.1 mV, d in 1e-5 of duty */
        uint16_t s = seq++;
        stream_cnt = 0;
        if (free_b >= 8u) {
            uint16_t ck;
            ring_put(0xA5u); ring_put(s & 0xFFu); ring_put(s >> 8);
            ring_put((uint16_t)a & 0xFFu); ring_put(((uint16_t)a >> 8) & 0xFFu);
            ring_put((uint16_t)b & 0xFFu); ring_put(((uint16_t)b >> 8) & 0xFFu);
            ck = (uint16_t)(0xA5u + (s & 0xFFu) + (s >> 8) + ((uint16_t)a & 0xFFu) + (((uint16_t)a >> 8) & 0xFFu) + ((uint16_t)b & 0xFFu) + (((uint16_t)b >> 8) & 0xFFu));
            ring_put(ck & 0xFFu);
        } else dropped++;
    }
    CPUTimer_clearOverflowFlag(CPUTIMER0_BASE);
    Interrupt_clearACKGroup(INTERRUPT_ACK_GROUP1);
    {
        uint32_t dt = t0 - HWREG(CPUTIMER2_BASE + CPUTIMER_O_TIM);   /* timer 2 counts down */
        isr_sum += dt; if (dt > isr_max) isr_max = dt; if (dt > 250u) isr_over++; isr_cnt++;
    }
}

/* reply frames: 0x5B, type, nwords, words low byte first, byte sum; sent from main ahead of the stream bytes */
static uint16_t rep[64]; static uint16_t rep_n = 0, rep_i = 0;
static void rep_begin(uint16_t type) { rep_n = 0; rep_i = 0; rep[rep_n++] = 0x5Bu; rep[rep_n++] = type; rep[rep_n++] = 0; }
static void rep_word(uint16_t w) { rep[rep_n++] = w & 0xFFu; rep[rep_n++] = (w >> 8) & 0xFFu; rep[2]++; }
static void rep_u32(uint32_t v) { rep_word((uint16_t)(v & 0xFFFFu)); rep_word((uint16_t)(v >> 16)); }
static void rep_f(float f) { cv.f = f; rep_u32(cv.u); }
static void rep_end(void) { uint16_t i, s = 0; for (i = 0; i < rep_n; i++) s += rep[i]; rep[rep_n++] = s & 0xFFu; }

static void drain(void)
{
    while (SCI_getTxFIFOStatus(SCIA_BASE) < SCI_FIFO_TX16) {
        if (rep_i < rep_n) SCI_writeCharNonBlocking(SCIA_BASE, rep[rep_i++]);
        else if (rtail != rhead) { SCI_writeCharNonBlocking(SCIA_BASE, ring[rtail]); rtail = (rtail + 1u) & (RING_N - 1u); }
        else break;
    }
}

static uint16_t cmd[9]; static uint16_t cmd_n = 0;
static void do_command(void)
{
    uint16_t op = cmd[1], a = cmd[2] | (cmd[3] << 8), b = cmd[4] | (cmd[5] << 8), cc = cmd[6] | (cmd[7] << 8);
    if (rep_i < rep_n) return;   /* a reply is still being sent */
    if (op == 'P') {            /* measure one frequency: a = m (frequency = m * 10 Hz), b = amplitude in 1e-5 duty */
        if (a == 0 || a > N_BIN / 4 || pt_state != ST_IDLE) return;
        for (cc = 0; cc < 6; cc++) acc[cc] = 0.0f;
        pt_m = a; inj_m = a; phase = 0; inj_amp = (float)b * 1e-5f; pt_count = 0; pt_state = ST_SETTLE;
    } else if (op == 'S') {     /* stream: a = decimation (0 off), b = injection m (0 none), cc = amplitude in 1e-5 duty */
        stream_dec = 0; rhead = 0; rtail = 0; stream_cnt = 0; if (a != 0) { seq = 0; dropped = 0; }
        if (pt_state == ST_IDLE) { inj_amp = 0.0f; inj_m = b; phase = 0; if (b != 0 && a != 0) inj_amp = (float)cc * 1e-5f; }
        stream_dec = a;
    } else if (op == 'Z') {     /* reset the interrupt-time and main-loop counters */
        DINT; isr_sum = 0; isr_max = 0; isr_cnt = 0; isr_over = 0; main_passes = 0; EINT;
    } else if (op == 'L') {     /* a = 1 loop interrupt on, 0 off (the loop state is kept) */
        if (a) { Interrupt_enable(INT_TIMER0); } else { Interrupt_disable(INT_TIMER0); }
        loop_on = a;
    } else if (op == 'Q') {     /* statistics */
        uint32_t s, m, n, p, dr, ov; uint16_t sq;
        DINT; s = isr_sum; m = isr_max; n = isr_cnt; p = main_passes; dr = dropped; sq = seq; ov = isr_over; EINT;
        rep_begin(0x51); rep_u32(s); rep_u32(m); rep_u32(n); rep_u32(p); rep_u32(dr); rep_word(sq); rep_word(loop_on); rep_u32(ov); rep_end();
    } else if (op == 'I') {     /* info */
        rep_begin(0x49); rep_u32(DEVICE_SYSCLK_FREQ); rep_f(LOOP_FS_HZ); rep_word(N_BIN); rep_word(SETTLE_N); rep_word(MEAS_N); rep_end();
    }
}

static void poll_rx(void)
{
    while (SCI_getRxFIFOStatus(SCIA_BASE) != SCI_FIFO_RX0) {
        uint16_t ch = SCI_readCharNonBlocking(SCIA_BASE) & 0xFFu;
        if (cmd_n == 0) { if (ch == 0x5Au) cmd[cmd_n++] = ch; }
        else {
            cmd[cmd_n++] = ch;
            if (cmd_n == 9) {
                uint16_t i, s = 0; for (i = 0; i < 8; i++) s += cmd[i];
                if ((s & 0xFFu) == cmd[8]) do_command();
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
    SCI_setConfig(SCIA_BASE, DEVICE_LSPCLK_FREQ, 115200, (SCI_CONFIG_WLEN_8 | SCI_CONFIG_STOP_ONE | SCI_CONFIG_PAR_NONE));
    SCI_enableFIFO(SCIA_BASE);
    SCI_resetRxFIFO(SCIA_BASE);
    SCI_resetTxFIFO(SCIA_BASE);
    SCI_enableModule(SCIA_BASE);
    SCI_resetChannels(SCIA_BASE);

    Interrupt_initModule();
    Interrupt_initVectorTable();
    Interrupt_register(INT_TIMER0, &ctrlISR);
    CPUTimer_stopTimer(CPUTIMER0_BASE); CPUTimer_stopTimer(CPUTIMER2_BASE);
    CPUTimer_setPeriod(CPUTIMER0_BASE, TIMER_RELOAD); CPUTimer_setPreScaler(CPUTIMER0_BASE, 0);
    CPUTimer_setPeriod(CPUTIMER2_BASE, 0xFFFFFFFFUL); CPUTimer_setPreScaler(CPUTIMER2_BASE, 0);
    CPUTimer_reloadTimerCounter(CPUTIMER0_BASE); CPUTimer_reloadTimerCounter(CPUTIMER2_BASE);
    CPUTimer_setEmulationMode(CPUTIMER0_BASE, CPUTIMER_EMULATIONMODE_RUNFREE);
    CPUTimer_setEmulationMode(CPUTIMER2_BASE, CPUTIMER_EMULATIONMODE_RUNFREE);
    CPUTimer_enableInterrupt(CPUTIMER0_BASE);
    Interrupt_enable(INT_TIMER0);
    CPUTimer_startTimer(CPUTIMER2_BASE);
    CPUTimer_startTimer(CPUTIMER0_BASE);
    EINT; ERTM;

    for (;;) {
        main_passes++;
        poll_rx();
        if (pt_state == ST_DONE) {
            uint16_t i;
            rep_begin(0x50); rep_word(pt_m);
            for (i = 0; i < 6; i++) rep_f(acc[i]);
            rep_end();
            pt_state = ST_IDLE;
        }
        drain();
    }
}

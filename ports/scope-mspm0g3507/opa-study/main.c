/* SPDX-License-Identifier: BSD-3-Clause
 * Lock-in self-test on the LP-MSPM0G3507. The 12-bit DAC makes a sine, inside the chip it feeds OPA1 (non-inverting,
 * gain set by command), OPA1's output is read by ADC1 channel 13 (or the DAC itself by ADC1 channel 0), TIMG0 triggers the
 * ADC at 50 kHz through the event fabric, and lockin.c demodulates the samples. One line per finished window goes out of
 * UART0 (the probe's serial port, 115200 8N1). Commands arrive on the same port, one per line:
 *   K <k>     cycles of the stimulus per 500-sample window (frequency = k * 100 Hz)
 *   A <code>  stimulus amplitude in DAC codes        D <code>  stimulus mid code
 *   P <mdeg>  stimulus phase in milli-degrees        G <0..5>  OPA1 gain index (1x 2x 4x 8x 16x 32x)
 *   Y <0..5>  the experiment that does not work: change the OPA1 gain registers in place while the OPA runs (the output rails; G re-initialises it)
 *   S <0|1>   stimulus on or off (off holds the mid code)       C <13|0>  ADC channel: 13 = OPA1 output, 0 = DAC direct
 *   T         time one sine+cosine pair: table look-up against MATHACL
 *   R         reset the chip (a new start-up, for repeat runs)
 *   M <n>     send n finished windows, then DONE     I  print the set-up
 * Every command is answered with OK. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "lockin.h"

#define NWIN   500u          /* samples per window: 10 ms at 50 kHz */
#define FS_HZ  50000u

static lockin_t L, snap;
static volatile int snap_ready;
static volatile uint32_t dropped;
static volatile uint32_t isr_sum, isr_cnt, isr_max_w;
static uint32_t snap_isr_mean, snap_isr_max;

/* configuration, changed by commands only while the timer is stopped */
static volatile uint32_t cfg_k = 10, cfg_amp = 1000, cfg_mid = 2048, cfg_offs = 0;
static volatile int cfg_stim = 1;
static int cfg_chan = 13, cfg_gain = 0, cfg_rri = 0, cfg_scomp = 20, cfg_msel = 0, cfg_gbw = 1;
static volatile int cfg_dirty;
static uint32_t dph, dstep;

static const DL_OPA_GAIN gains[6] = { DL_OPA_GAIN_N0_P1, DL_OPA_GAIN_N1_P2, DL_OPA_GAIN_N3_P4, DL_OPA_GAIN_N7_P8,
                                      DL_OPA_GAIN_N15_P16, DL_OPA_GAIN_N31_P32 };

/* gain index 0: unity buffer (inverting input N-mux = RTOP, the output). 1..5: N-mux = RTAP and the feedback ladder gives 2x to 32x. */
static void set_gain(int g)
{
    DL_OPA_Config c = { .pselChannel = DL_OPA_PSEL_DAC_OUT, .nselChannel = g ? DL_OPA_NSEL_RTAP : DL_OPA_NSEL_RTOP, .mselChannel = cfg_msel ? DL_OPA_MSEL_OPEN : DL_OPA_MSEL_GND,
                        .gain = gains[g], .outputPinState = DL_OPA_OUTPUT_PIN_DISABLED, .choppingMode = DL_OPA_CHOPPING_MODE_DISABLE };
    DL_OPA_disable(OPA_0_INST);
    DL_OPA_init(OPA_0_INST, &c);
    DL_OPA_setGainBandwidth(OPA_0_INST, cfg_gbw ? DL_OPA_GBW_HIGH : DL_OPA_GBW_LOW);
    if (cfg_rri) DL_OPA_enableRailToRailInput(OPA_0_INST); else DL_OPA_disableRailToRailInput(OPA_0_INST);   /* first try (after enable) did not stick: rri_reg read 0 */
    DL_OPA_enable(OPA_0_INST);
    delay_cycles(2000);                 /* 25 us at 80 MHz, OPA enable time is 6 us typ at this bandwidth */
    cfg_gain = g;
}


static inline void dac_write(uint32_t ph)
{
    int32_t code = (int32_t)cfg_mid;
    if (cfg_stim) code += (int32_t)(((int32_t)cfg_amp * lockin_sin(ph) + 16384) >> 15);
    if (code < 0) code = 0; if (code > 4095) code = 4095;
    DL_DAC12_output12(DAC0, (uint32_t)code);
}

void ADC12_0_INST_IRQHandler(void)
{
    uint32_t t0 = SysTick->VAL;
    if (DL_ADC12_getPendingInterrupt(ADC12_0_INST) != DL_ADC12_IIDX_MEM0_RESULT_LOADED) return;
    uint16_t x = DL_ADC12_getMemResult(ADC12_0_INST, DL_ADC12_MEM_IDX_0);
    DL_ADC12_enableConversions(ADC12_0_INST);
    if (cfg_dirty) {                       /* new settings: this sample came from the old ones, drop it and restart */
        dstep = lockin_step_from_cycles(cfg_k, NWIN);
        lockin_start(&L, dstep, NWIN, 0);
        dph = cfg_offs; dac_write(dph);
        isr_sum = isr_cnt = isr_max_w = 0;
        cfg_dirty = 0;
        return;
    }
    int done = lockin_push(&L, x);
    dph += dstep;
    if (done) {
        snap = L;                          /* the divisions happen in main(), not here */
        if (snap_ready) dropped++;
        snap_isr_mean = isr_cnt ? isr_sum / isr_cnt : 0; snap_isr_max = isr_max_w;
        snap_ready = 1;
        lockin_start(&L, dstep, NWIN, 0);
        dph = cfg_offs;
        isr_sum = isr_cnt = isr_max_w = 0;
    }
    dac_write(dph);
    uint32_t c = (t0 - SysTick->VAL) & 0xFFFFFF;
    isr_sum += c; isr_cnt++; if (c > isr_max_w) isr_max_w = c;
}

static void tx_str(const char *s) { while (*s) { while (DL_UART_Main_isTXFIFOFull(UART_0_INST)) {} DL_UART_Main_transmitData(UART_0_INST, (uint8_t)*s++); } }
static int rx_line(char *b, int n)    /* non-blocking: returns length when a line is complete, else -1 */
{
    static int len;
    while (!DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) {
        char ch = (char)DL_UART_Main_receiveData(UART_0_INST);
        if (ch == '\r' || ch == '\n') { if (len) { b[len] = 0; int r = len; len = 0; return r; } continue; }
        if (len < n - 1) b[len++] = ch;
    }
    return -1;
}

static void stop_run(void)  { DL_TimerG_stopCounter(TIMER_0_INST); for (volatile int i = 0; i < 200000; i++) {} }
static void start_run(int stale_windows_to_skip)
{
    (void)stale_windows_to_skip;
    cfg_dirty = 1; snap_ready = 0;
    DL_TimerG_startCounter(TIMER_0_INST);
}

static void print_setup(void)
{
    char b[240];
    snprintf(b, sizeof b, "I fs=%u N=%u cpu=%u k=%u f_hz=%u amp=%u mid=%u offs_q32=%u chan=%d gain=%d stim=%d rri=%d scomp=%d msel_open=%d gbw_high=%d rri_reg=%d\n", FS_HZ, NWIN,
             (unsigned)CPUCLK_FREQ, (unsigned)cfg_k, (unsigned)(cfg_k * 100u), (unsigned)cfg_amp, (unsigned)cfg_mid, (unsigned)cfg_offs,
             cfg_chan, cfg_gain, cfg_stim, cfg_rri, cfg_scomp, cfg_msel, cfg_gbw, (int)DL_OPA_isRailToRailInputEnabled(OPA_0_INST));
    tx_str(b);
}

static void send_windows(int n)
{
    char b[200]; int seq = 0, skip = 3;           /* three windows after a change are thrown away: OPA/DAC settle, ADC channel switch */
    snap_ready = 0;
    while (seq < n) {
        if (!snap_ready) continue;
        lockin_t s = snap; uint32_t im = snap_isr_mean, ix = snap_isr_max; uint32_t dr = dropped;
        snap_ready = 0;
        if (skip) { skip--; continue; }
        lockin_result_t r; lockin_result(&s, &r);
        snprintf(b, sizeof b, "W %d %lu %ld %ld %ld %ld %lu %lu %lu %lu\n", seq, (unsigned long)r.mag_q8, (long)lockin_phase_mdeg(r.phase_q32),
                 (long)r.i_q8, (long)r.q_q8, (long)r.dc_q8, (unsigned long)r.var_q8, (unsigned long)im, (unsigned long)ix, (unsigned long)dr);
        tx_str(b); seq++;
    }
    tx_str("DONE\n");
}

/* T: cycles for one sine+cosine pair, table look-up (lockin.c) against the MATHACL SINCOS operation (10 iterations, Q31). The timer and
 * the ADC interrupt are stopped while it runs; phases are spread so neither side gets a cache or constant advantage (there is no cache). */
static const DL_MathACL_operationConfig sc_cfg = { .opType = DL_MATHACL_OP_TYPE_SINCOS, .opSign = DL_MATHACL_OPSIGN_UNSIGNED,
                                                   .iterations = 10, .scaleFactor = 0, .qType = DL_MATHACL_Q_TYPE_Q31 };
static void time_trig(void)
{
    char b[160]; volatile int32_t sink = 0; uint32_t ph = 12345, a, c0, c1, c2, n = 2000;
    NVIC_DisableIRQ(ADC12_0_INST_INT_IRQN);
    SysTick->VAL = 0; a = SysTick->VAL; for (uint32_t i = 0; i < n; i++) { sink += (int32_t)ph; ph += 2654435761u; } c0 = (a - SysTick->VAL) & 0xFFFFFF;
    SysTick->VAL = 0; a = SysTick->VAL; for (uint32_t i = 0; i < n; i++) { sink += lockin_sin(ph) + lockin_cos(ph); ph += 2654435761u; } c1 = (a - SysTick->VAL) & 0xFFFFFF;
    SysTick->VAL = 0; a = SysTick->VAL;
    for (uint32_t i = 0; i < n; i++) { DL_MathACL_startSinCosOperation(MATHACL, &sc_cfg, ph); DL_MathACL_waitForOperation(MATHACL);
                                       sink += (int32_t)DL_MathACL_getResultOne(MATHACL) + (int32_t)DL_MathACL_getResultTwo(MATHACL); ph += 2654435761u; }
    c2 = (a - SysTick->VAL) & 0xFFFFFF;
    snprintf(b, sizeof b, "T n=%u loop=%u table=%u mathacl=%u (cycles for n sin+cos pairs, 24-bit counter)\n", (unsigned)n, (unsigned)c0, (unsigned)c1, (unsigned)c2);
    tx_str(b);
    NVIC_EnableIRQ(ADC12_0_INST_INT_IRQN);
}

static void set_chan(int c)
{
    DL_ADC12_disableConversions(ADC12_0_INST);
    DL_ADC12_configConversionMem(ADC12_0_INST, ADC12_0_ADCMEM_0, c == 0 ? DL_ADC12_INPUT_CHAN_0 : DL_ADC12_INPUT_CHAN_13,
        DL_ADC12_REFERENCE_VOLTAGE_VDDA, DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED,
        DL_ADC12_BURN_OUT_SOURCE_DISABLED, DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
    DL_ADC12_enableConversions(ADC12_0_INST);
    cfg_chan = c;
}

int main(void)
{
    SYSCFG_DL_init();
    SysTick->LOAD = 0xFFFFFF; SysTick->VAL = 0; SysTick->CTRL = 5;      /* free-running down counter at the CPU clock */
    dstep = lockin_step_from_cycles(cfg_k, NWIN);
    NVIC_EnableIRQ(ADC12_0_INST_INT_IRQN);
    tx_str("opa-study ready\n");
    print_setup();
    start_run(0);
    char line[48];
    for (;;) {
        int n = rx_line(line, sizeof line);
        if (n < 0) continue;
        char c = line[0]; long v = (n > 1) ? strtol(line + 1, 0, 10) : 0;
        int ok = 1;
        switch (c) {
        case 'K': if (v >= 1 && v <= 240) { stop_run(); cfg_k = (uint32_t)v; start_run(0); } else ok = 0; break;
        case 'A': if (v >= 0 && v <= 2047) { cfg_amp = (uint32_t)v; cfg_dirty = 1; } else ok = 0; break;
        case 'D': if (v >= 0 && v <= 4095) { cfg_mid = (uint32_t)v; cfg_dirty = 1; } else ok = 0; break;
        case 'P': cfg_offs = (uint32_t)(int32_t)(((int64_t)v << 32) / 360000); cfg_dirty = 1; break;
        case 'G': if (v >= 0 && v <= 5) { stop_run(); set_gain((int)v); start_run(0); } else ok = 0; break;
        case 'Y': stop_run(); DL_OPA_setInvertingInputChannel(OPA_0_INST, v ? DL_OPA_NSEL_RTAP : DL_OPA_NSEL_RTOP); DL_OPA_setGain(OPA_0_INST, gains[v]); cfg_gain = (int)v; start_run(0); break;
        case 'S': cfg_stim = (v != 0); cfg_dirty = 1; break;
        case 'C': if (v == 0 || v == 13) { stop_run(); set_chan((int)v); start_run(0); } else ok = 0; break;
        case 'M': tx_str("OK\n"); send_windows((int)v); continue;
        case 'I': print_setup(); break;
        case 'T': time_trig(); break;
        case 'E': if (v == 0 || v == 1) { stop_run(); cfg_rri = (int)v; set_gain(cfg_gain); start_run(0); } else ok = 0; break;
        case 'W': if (v >= 1 && v <= 255) { stop_run(); DL_ADC12_disableConversions(ADC12_0_INST); DL_ADC12_setSampleTime0(ADC12_0_INST, (uint32_t)v); DL_ADC12_enableConversions(ADC12_0_INST); cfg_scomp = (int)v; start_run(0); } else ok = 0; break;
        case 'B': if (v == 0 || v == 1) { stop_run(); cfg_gbw = (int)v; set_gain(cfg_gain); start_run(0); } else ok = 0; break;
        case 'U': if (v == 0 || v == 1) { stop_run(); cfg_msel = (int)v; set_gain(cfg_gain); start_run(0); } else ok = 0; break;
        case 'R': tx_str("OK\n"); while (!DL_UART_Main_isTXFIFOEmpty(UART_0_INST) || DL_UART_Main_isBusy(UART_0_INST)) {} NVIC_SystemReset(); break;
        default: ok = 0;
        }
        tx_str(ok ? "OK\n" : "ERR\n");
    }
}

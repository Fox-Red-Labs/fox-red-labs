/* SPDX-License-Identifier: BSD-3-Clause
 * Scope example for the LP-MSPM0G3507: a timer event starts each ADC1 conversion (with no period given the ADC runs free) and a DMA channel drops the results into a ring in RAM;
 * the CPU only scans the ring for a trigger (scope/scope.c) and then sends the window out of UART0 in framed binary. A second DMA channel plays a
 * table into the 12-bit DAC at 1 Msps, so sine, square and ramp test signals reach ADC1 channel 0 inside the chip (and channel 13 through OPA1) with nothing wired.
 * Commands arrive on UART0 (921600 8N1 on the probe's port), one per line, numbers in decimal:
 *   I                                   print the set-up
 *   A <bits 8|10|12> <nch 1|2> <cycles> [period]  ADC resolution, channels (1: channel 0, the DAC; 2: channel 0 then channel 13 = OPA1), sample time in ADC clocks (40 MHz); with a period (4 to 65535 timer ticks of 25 ns) TIMG0 paces the conversions, without one the ADC runs free
 *   T <ch> <level> <edge 0|1> <hyst> <pre> <post>   trigger (edge 0 rising, 1 falling); pre + post at most 1024 frames
 *   C [decim]                           arm, wait up to 300 ms, send the window (descriptor frame, then data frames), then a TX line
 *   Q                                   measure the real sample rate against SysTick over 64 trips round the ring
 *   V <wave 0|1|2> <m> <npts> <amp> <mid>  DAC table of npts entries (8 to 256) holding m cycles of sine (0), square (1) or ramp (2); the DAC steps at 1 Msps
 *   K <src 0|1|2> <div 1|2|4|8>         ADC clock: 0 ULPCLK (40 MHz), 1 SYSOSC (32 MHz), 2 HFCLK (40 MHz crystal), divided; applies from the next A or C
 *   O <0|1>                             OPA1 as a buffer (0) or with gain 2 (1)
 *   X [n]                               dump the first n (default 16, at most 512) ring words as text (debug); Y [n] the same for the DAC table
 *   R                                   reset the chip
 * Every command answers OK or ERR (C answers with frames first). */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "scope.h"
#include "lockin.h"

#define RING_FRAMES 2048u
#define CPU_HZ      80000000u

static uint16_t ring[RING_FRAMES * 2u] __attribute__((aligned(4)));
static uint16_t dactab[256] __attribute__((aligned(4)));
static scope_t S;
static scope_cfg_t cfg = { 0, SCOPE_RISING, 2048, 20, 256, 768 };
static int cfg_bits = 12, cfg_nch = 1, cfg_cycles = 20, cfg_opa2 = 0, cfg_fifo = 0;
static uint32_t dac_npts = 100, dac_m = 2;

/* trips round the ring, counted by the DMA done interrupt; the time of each trip is a SysTick difference */
static volatile uint32_t wraps, trip_n, trip_sum, trip_min, trip_max, trip_last;

void ADC12_0_INST_IRQHandler(void)
{
    if (DL_ADC12_getPendingInterrupt(ADC12_0_INST) != DL_ADC12_IIDX_DMA_DONE) return;
    uint32_t now = SysTick->VAL;
    uint32_t d = (trip_last - now) & 0xFFFFFFu;
    trip_last = now;
    if (wraps != 0u) { trip_sum += d; trip_n++; if (d < trip_min) trip_min = d; if (d > trip_max) trip_max = d; }
    wraps++;
}

/* DMA transfers per trip round the ring: FIFO mode moves a 32-bit word of two results, direct mode one 16-bit result */
static inline uint32_t ring_words(void) { return cfg_fifo ? RING_FRAMES * (uint32_t)cfg_nch / 2u : RING_FRAMES * (uint32_t)cfg_nch; }

/* frames the DMA has written since the ADC started: words done = trips * ring words + (ring words - words left) */
static uint32_t frames_written(void)
{
    uint32_t w1, left;
    do { w1 = wraps; left = DL_DMA_getTransferSize(DMA, DMA_CH0_CHAN_ID); } while (w1 != wraps);
    uint32_t words = w1 * ring_words() + (ring_words() - left);
    return cfg_fifo ? words * 2u / (uint32_t)cfg_nch : words / (uint32_t)cfg_nch;
}

/* K: ADC clock source (0 ULPCLK 40 MHz, 1 SYSOSC 32 MHz, 2 HFCLK 40 MHz) and divide (1, 2, 4, 8); the new clock takes effect with the next A or C */
static int adc_src = 0, adc_div = 1;
static void adc_clock_apply(int src, int div)
{
    uint32_t mhz = (src == 1 ? 32u : 40u) / (uint32_t)div;
    DL_ADC12_ClockConfig c;
    c.clockSel = src == 1 ? DL_ADC12_CLOCK_SYSOSC : src == 2 ? DL_ADC12_CLOCK_HFCLK : DL_ADC12_CLOCK_ULPCLK;
    c.divideRatio = div == 1 ? DL_ADC12_CLOCK_DIVIDE_1 : div == 2 ? DL_ADC12_CLOCK_DIVIDE_2 : div == 4 ? DL_ADC12_CLOCK_DIVIDE_4 : DL_ADC12_CLOCK_DIVIDE_8;
    c.freqRange = mhz > 32u ? DL_ADC12_CLOCK_FREQ_RANGE_32_TO_40 : mhz > 24u ? DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32 : mhz > 20u ? DL_ADC12_CLOCK_FREQ_RANGE_20_TO_24 :
                  mhz > 16u ? DL_ADC12_CLOCK_FREQ_RANGE_16_TO_20 : mhz > 8u ? DL_ADC12_CLOCK_FREQ_RANGE_8_TO_16 : mhz > 4u ? DL_ADC12_CLOCK_FREQ_RANGE_4_TO_8 : DL_ADC12_CLOCK_FREQ_RANGE_1_TO_4;
    DL_ADC12_setClockConfig(ADC12_0_INST, &c);
}
static void adc_clock(int src, int div) { adc_src = src; adc_div = div; }


static uint32_t cfg_dmacnt = 1;
static uint32_t cfg_period;          /* 0: ADC free-running; else timer ticks (25 ns) between conversions */
static void adc_setup(int bits, int nch, int cycles)
{
    DL_TimerG_stopCounter(TIMER_0_INST);
    DL_DMA_disableChannel(DMA, DMA_CH0_CHAN_ID);
    DL_ADC12_reset(ADC12_0_INST);                       /* a full reset and the whole set-up again every time: a re-start on a running ADC left the DMA with nothing */
    DL_ADC12_enablePower(ADC12_0_INST);
    delay_cycles(POWER_STARTUP_DELAY);
    adc_clock_apply(adc_src, adc_div);
    DL_ADC12_SAMP_CONV_RES res = bits == 8 ? DL_ADC12_SAMP_CONV_RES_8_BIT : bits == 10 ? DL_ADC12_SAMP_CONV_RES_10_BIT : DL_ADC12_SAMP_CONV_RES_12_BIT;
    if (nch == 2)
        DL_ADC12_initSeqSample(ADC12_0_INST, DL_ADC12_REPEAT_MODE_ENABLED, DL_ADC12_SAMPLING_SOURCE_AUTO, cfg_period ? DL_ADC12_TRIG_SRC_EVENT : DL_ADC12_TRIG_SRC_SOFTWARE,
                               DL_ADC12_SEQ_START_ADDR_00, DL_ADC12_SEQ_END_ADDR_01, res, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);
    else
        DL_ADC12_initSingleSample(ADC12_0_INST, DL_ADC12_REPEAT_MODE_ENABLED, DL_ADC12_SAMPLING_SOURCE_AUTO, cfg_period ? DL_ADC12_TRIG_SRC_EVENT : DL_ADC12_TRIG_SRC_SOFTWARE,
                                  res, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);
    DL_ADC12_configConversionMem(ADC12_0_INST, DL_ADC12_MEM_IDX_0, DL_ADC12_INPUT_CHAN_0, DL_ADC12_REFERENCE_VOLTAGE_VDDA,
        DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED,
        cfg_period ? DL_ADC12_TRIGGER_MODE_TRIGGER_NEXT : DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
    if (nch == 2)
        DL_ADC12_configConversionMem(ADC12_0_INST, DL_ADC12_MEM_IDX_1, DL_ADC12_INPUT_CHAN_13, DL_ADC12_REFERENCE_VOLTAGE_VDDA,
            DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED,
            DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
    if (cfg_fifo) DL_ADC12_enableFIFO(ADC12_0_INST); else DL_ADC12_disableFIFO(ADC12_0_INST);
    DL_ADC12_setPowerDownMode(ADC12_0_INST, DL_ADC12_POWER_DOWN_MODE_MANUAL);
    DL_ADC12_setSampleTime0(ADC12_0_INST, (uint32_t)cycles);
    DL_ADC12_enableDMA(ADC12_0_INST);
    DL_ADC12_setDMASamplesCnt(ADC12_0_INST, cfg_dmacnt);
    DL_ADC12_enableDMATrigger(ADC12_0_INST, cfg_fifo ? DL_ADC12_DMA_MEM10_RESULT_LOADED : (nch == 2 ? DL_ADC12_DMA_MEM1_RESULT_LOADED : DL_ADC12_DMA_MEM0_RESULT_LOADED));
    DL_ADC12_clearInterruptStatus(ADC12_0_INST, DL_ADC12_INTERRUPT_DMA_DONE);
    DL_ADC12_enableInterrupt(ADC12_0_INST, DL_ADC12_INTERRUPT_DMA_DONE);
    cfg_bits = bits; cfg_nch = nch; cfg_cycles = cycles;
    scope_init(&S, ring, RING_FRAMES, (uint8_t)nch, (uint8_t)bits);
    memset(ring, 0, sizeof ring);
    DL_DMA_setSrcWidth(DMA, DMA_CH0_CHAN_ID, cfg_fifo ? DL_DMA_WIDTH_WORD : DL_DMA_WIDTH_HALF_WORD);
    DL_DMA_setDestWidth(DMA, DMA_CH0_CHAN_ID, cfg_fifo ? DL_DMA_WIDTH_WORD : DL_DMA_WIDTH_HALF_WORD);
    DL_DMA_setSrcAddr(DMA, DMA_CH0_CHAN_ID, cfg_fifo ? (uint32_t)DL_ADC12_getFIFOAddress(ADC12_0_INST) : (uint32_t)DL_ADC12_getMemResultAddress(ADC12_0_INST, DL_ADC12_MEM_IDX_0));
    DL_DMA_setDestAddr(DMA, DMA_CH0_CHAN_ID, (uint32_t)ring);
    DL_DMA_setTransferSize(DMA, DMA_CH0_CHAN_ID, ring_words());
    wraps = trip_n = trip_sum = trip_max = 0; trip_min = 0xFFFFFFu; trip_last = SysTick->VAL;
    DL_DMA_enableChannel(DMA, DMA_CH0_CHAN_ID);
    DL_ADC12_setSubscriberChanID(ADC12_0_INST, ADC12_0_INST_SUB_CH);
    DL_ADC12_enableConversions(ADC12_0_INST);
    if (cfg_period) { DL_TimerG_setLoadValue(TIMER_0_INST, cfg_period - 1u); DL_TimerG_startCounter(TIMER_0_INST); }
    else DL_ADC12_startConversion(ADC12_0_INST);
}

static void adc_stop(void) { DL_TimerG_stopCounter(TIMER_0_INST); DL_ADC12_stopConversion(ADC12_0_INST); DL_DMA_disableChannel(DMA, DMA_CH0_CHAN_ID); }   /* the timer and the DMA stop too: the window must not change while it is sent */

static void dac_play(int wave, uint32_t m, uint32_t npts, int32_t amp, int32_t mid)
{
    for (uint32_t i = 0; i < npts; i++) {
        uint32_t ph = (uint32_t)(((uint64_t)((i * m) % npts) << 32) / npts);       /* 0 .. 2^32 for one cycle */
        int32_t v;
        if (wave == 0) v = mid + (((int32_t)amp * lockin_sin(ph) + 16384) >> 15);
        else if (wave == 1) v = mid + (ph < 0x80000000u ? amp : -amp);
        else v = mid - amp + (int32_t)(((uint64_t)ph * (uint64_t)(2 * amp)) >> 32);
        dactab[i] = (uint16_t)(v < 0 ? 0 : v > 4095 ? 4095 : v);
    }
    DL_DMA_disableChannel(DMA, DMA_CH1_CHAN_ID);
    DL_DMA_setSrcAddr(DMA, DMA_CH1_CHAN_ID, (uint32_t)dactab);
    DL_DMA_setDestAddr(DMA, DMA_CH1_CHAN_ID, (uint32_t)&DAC0->DATA0);
    DL_DMA_setTransferSize(DMA, DMA_CH1_CHAN_ID, npts);
    DL_DMA_enableChannel(DMA, DMA_CH1_CHAN_ID);
    dac_npts = npts; dac_m = m;
}

static void opa_set(int g2)
{
    DL_OPA_Config c = { .pselChannel = DL_OPA_PSEL_DAC_OUT, .nselChannel = g2 ? DL_OPA_NSEL_RTAP : DL_OPA_NSEL_RTOP, .mselChannel = DL_OPA_MSEL_GND,
                        .gain = g2 ? DL_OPA_GAIN_N1_P2 : DL_OPA_GAIN_N0_P1, .outputPinState = DL_OPA_OUTPUT_PIN_DISABLED, .choppingMode = DL_OPA_CHOPPING_MODE_DISABLE };
    DL_OPA_disable(OPA_0_INST);
    DL_OPA_init(OPA_0_INST, &c);
    DL_OPA_setGainBandwidth(OPA_0_INST, DL_OPA_GBW_HIGH);
    DL_OPA_enable(OPA_0_INST);
    delay_cycles(2000);
    cfg_opa2 = g2;
}

/* ---- UART ---- */
static void tx_byte(uint8_t b) { while (DL_UART_Main_isTXFIFOFull(UART_0_INST)) {} DL_UART_Main_transmitData(UART_0_INST, b); }
static __attribute__((noinline)) void tx_str(const char *s) { while (*s) tx_byte((uint8_t)*s++); }
static __attribute__((noinline)) void tx_num(uint32_t v)
{
    char b[11]; int n = 0;
    do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) tx_byte((uint8_t)b[--n]);
}
static __attribute__((noinline)) void tx_kv(const char *k, uint32_t v) { tx_str(k); tx_byte('='); tx_num(v); tx_byte(' '); }
static uint32_t tx_bytes;
static int put(void *ctx, const uint8_t *p, size_t n) { (void)ctx; for (size_t i = 0; i < n; i++) tx_byte(p[i]); tx_bytes += (uint32_t)n; return 0; }
static void tx_wait(void) { while (!DL_UART_Main_isTXFIFOEmpty(UART_0_INST) || DL_UART_Main_isBusy(UART_0_INST)) {} }

static int rx_line(char *b, int n)
{
    static int len;
    while (!DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) {
        char ch = (char)DL_UART_Main_receiveData(UART_0_INST);
        if (ch == '\r' || ch == '\n') { if (len) { b[len] = 0; int r = len; len = 0; return r; } continue; }
        if (len < n - 1) b[len++] = ch;
    }
    return -1;
}

static int parse(const char *p, long *v, int max)
{
    int n = 0;
    while (*p && n < max) {
        while (*p == ' ') p++;
        if (!*p) break;
        char *e; v[n++] = strtol(p, &e, 10);
        if (e == p) return -1;
        p = e;
    }
    return n;
}

static void print_setup(void)
{
    tx_str("I "); tx_kv("cpu", CPU_HZ); tx_kv("bits", (uint32_t)cfg_bits); tx_kv("nch", (uint32_t)cfg_nch); tx_kv("cycles", (uint32_t)cfg_cycles); tx_kv("period", cfg_period);
    tx_kv("ring", RING_FRAMES); tx_kv("trig_ch", cfg.ch); tx_kv("level", cfg.level); tx_kv("edge", cfg.edge); tx_kv("hyst", cfg.hyst);
    tx_kv("pre", cfg.pre); tx_kv("post", cfg.post); tx_kv("dac_npts", dac_npts); tx_kv("dac_m", dac_m); tx_kv("opa2", (uint32_t)cfg_opa2); tx_kv("adc_src", (uint32_t)adc_src); tx_kv("adc_div", (uint32_t)adc_div); tx_str("\n");
}

/* real sample rate of one channel: ring frames per trip x 80 MHz / mean trip cycles */
static uint32_t measured_rate(void)
{
    uint64_t num = (uint64_t)RING_FRAMES * trip_n * CPU_HZ;
    return trip_sum ? (uint32_t)(num / trip_sum) : 0u;
}

static void cmd_q(void)
{
    adc_setup(cfg_bits, cfg_nch, cfg_cycles);
    uint32_t spent = 0, last = SysTick->VAL;
    while (trip_n < 64u && spent < CPU_HZ / 2u) { uint32_t now = SysTick->VAL; spent += (last - now) & 0xFFFFFFu; last = now; }
    if (trip_n < 64u) { tx_str("Q NOTRIPS "); tx_kv("trips", trip_n); tx_kv("dma_left", DL_DMA_getTransferSize(DMA, DMA_CH0_CHAN_ID)); tx_kv("period", cfg_period); tx_str("\n"); return; }
    uint32_t sps = measured_rate();
    tx_str("Q "); tx_kv("trips", trip_n); tx_kv("cycles", trip_sum); tx_kv("min", trip_min); tx_kv("max", trip_max); tx_kv("frames_per_trip", RING_FRAMES);
    tx_kv("sps_per_ch", sps); tx_kv("bits", (uint32_t)cfg_bits); tx_kv("nch", (uint32_t)cfg_nch); tx_kv("cycles_adc", (uint32_t)cfg_cycles); tx_kv("period", cfg_period); tx_str("\n");
}

static void cmd_c(long decim)
{
    uint32_t sps;
    adc_setup(cfg_bits, cfg_nch, cfg_cycles);
    { uint32_t sp = 0, la = SysTick->VAL; while (trip_n < 4u && sp < CPU_HZ / 2u) { uint32_t now = SysTick->VAL; sp += (la - now) & 0xFFFFFFu; la = now; } }   /* a few trips for a rate figure that goes with this capture */
    if (trip_n < 4u) { tx_str("NOTRIPS\n"); return; }
    sps = measured_rate();
    scope_arm(&S, frames_written(), &cfg);
    uint32_t t0 = SysTick->VAL, spent = 0, last = t0;
    uint8_t st;
    do {
        st = scope_scan(&S, frames_written());
        uint32_t now = SysTick->VAL; spent += (last - now) & 0xFFFFFFu; last = now;
    } while (st != SCOPE_DONE && spent < CPU_HZ / 1000u * 300u);
    adc_stop();
    uint32_t w_stop = frames_written() + 4u;                     /* a few frames may still be in the FIFO */
    if (st != SCOPE_DONE) { tx_str("TIMEOUT\n"); return; }
    if (!scope_window_valid(&S, w_stop)) { tx_str("OVERWRITTEN\n"); return; }
    static uint16_t seq;
    tx_bytes = 0;
    uint32_t a = SysTick->VAL;
    int nf = scope_send_capture(&S, (uint16_t)decim, sps, (uint16_t)S.overruns, &seq, put, 0);
    tx_wait();
    uint32_t cyc = (a - SysTick->VAL) & 0xFFFFFFu;
    tx_str("TX "); tx_kv("frames", (uint32_t)nf); tx_kv("bytes", tx_bytes); tx_kv("cycles", cyc); tx_kv("us", (uint32_t)((uint64_t)cyc * 1000000u / CPU_HZ));
    tx_kv("sps_per_ch", sps); tx_kv("overruns", S.overruns); tx_str("\n");
}

int main(void)
{
    SYSCFG_DL_init();
    SysTick->LOAD = 0xFFFFFF; SysTick->VAL = 0; SysTick->CTRL = 5;      /* free-running down counter at the CPU clock */
    NVIC_EnableIRQ(ADC12_0_INST_INT_IRQN);
    dac_play(0, 2, 100, 1800, 2048);                                    /* 20 kHz sine, 50 points a cycle */
    adc_setup(12, 2, 20);
    tx_str("scope-mspm0g3507 ready\n");
    print_setup();
    char line[64];
    for (;;) {
        int n = rx_line(line, sizeof line);
        if (n < 0) continue;
        long v[8]; int k = parse(line + 1, v, 8);
        int ok = k >= 0;
        switch (line[0]) {
        case 'I': print_setup(); break;
        case 'A': if (k == 4 && v[3] >= 4 && v[3] <= 65535 && (v[0] == 8 || v[0] == 10 || v[0] == 12) && v[1] == 1 && v[2] >= 1 && v[2] <= 255) { cfg_period = k == 4 ? (uint32_t)v[3] : 0u; adc_setup((int)v[0], (int)v[1], (int)v[2]); } else ok = 0; break;
        case 'T': if (k == 6 && v[0] >= 0 && v[0] < cfg_nch && v[1] >= 0 && v[1] <= 4095 && (v[2] == 0 || v[2] == 1) && v[3] >= 0 && v[4] >= 0 && v[5] >= 1 && v[4] + v[5] <= 1024) {
                  cfg = (scope_cfg_t){ (uint8_t)v[0], (uint8_t)v[2], (uint16_t)v[1], (uint16_t)v[3], (uint32_t)v[4], (uint32_t)v[5] }; } else ok = 0; break;
        case 'V': if (k == 5 && v[0] >= 0 && v[0] <= 2 && v[1] >= 1 && v[2] >= 8 && v[2] <= 256 && v[1] * 2 <= v[2] && v[3] >= 0 && v[3] <= 2047 && v[4] >= 0 && v[4] <= 4095) dac_play((int)v[0], (uint32_t)v[1], (uint32_t)v[2], (int32_t)v[3], (int32_t)v[4]); else ok = 0; break;
        case 'O': if (k == 1 && (v[0] == 0 || v[0] == 1)) opa_set((int)v[0]); else ok = 0; break;
        case 'R': tx_str("OK\n"); tx_wait(); NVIC_SystemReset(); break;
        case 'K': if (k == 2 && v[0] >= 0 && v[0] <= 2 && (v[1] == 1 || v[1] == 2 || v[1] == 4 || v[1] == 8)) adc_clock((int)v[0], (int)v[1]); else ok = 0; break;
        case 'F': if (k == 1 && (v[0] == 0 || v[0] == 1)) { cfg_fifo = (int)v[0]; adc_setup(cfg_bits, cfg_nch, cfg_cycles); } else ok = 0; break;
        case 'E': { tx_str("E "); tx_kv("tcnt", DL_TimerG_getTimerCount(TIMER_0_INST)); tx_kv("tcnt2", DL_TimerG_getTimerCount(TIMER_0_INST)); tx_kv("mem0", DL_ADC12_getMemResult(ADC12_0_INST, DL_ADC12_MEM_IDX_0));
                    tx_kv("status", DL_ADC12_getStatus(ADC12_0_INST)); tx_kv("sub", DL_ADC12_getSubscriberChanID(ADC12_0_INST)); tx_kv("pub", DL_TimerG_getPublisherChanID(TIMER_0_INST, DL_TIMERG_PUBLISHER_INDEX_0));
                    tx_kv("dma_left", DL_DMA_getTransferSize(DMA, DMA_CH0_CHAN_ID)); tx_str("\n"); } break;
        case 'D': if (k == 1 && (v[0] == 0 || v[0] == 1)) { if (v[0]) DL_DMA_enableChannel(DMA, DMA_CH1_CHAN_ID); else DL_DMA_disableChannel(DMA, DMA_CH1_CHAN_ID); } else ok = 0; break;
        case 'S': if (k == 1 && v[0] >= 1 && v[0] <= 12) cfg_dmacnt = (uint32_t)v[0]; else ok = 0; break;
        case 'Q': cmd_q(); break;
        case 'C': cmd_c(k >= 1 && v[0] >= 1 ? v[0] : 1); break;
        case 'X': { int nx = (k >= 1 && v[0] >= 1 && v[0] <= 512) ? (int)v[0] : 16; for (int i = 0; i < nx; i++) { tx_num(ring[i]); tx_byte(i == nx - 1 ? '\n' : ' '); } } break;
        case 'Y': { int nx = (k >= 1 && v[0] >= 1 && v[0] <= 256) ? (int)v[0] : 16; for (int i = 0; i < nx; i++) { tx_num(dactab[i]); tx_byte(i == nx - 1 ? '\n' : ' '); } } break;
        default: ok = 0;
        }
        tx_str(ok ? "OK\n" : "ERR\n");
    }
}

/* Float FFT timing on the LAUNCHXL-F2800137 with TI's C28x FPU DSP library (C2000Ware 26.02,
   libraries/dsp/FPU/c28, c28x_fpu_dsp_library_eabi.lib), bare metal, 120 MHz.
   Complex FFT (CFFT_f32, twiddles from CFFT_f32_sincostable) at 256 and 1024 points and real
   FFT (RFFT_f32) at 256 and 1024 points. Input re-copied before each run (not timed); best of 5.
   Cycles from CPU Timer 1 at SYSCLK. Input and output are left in RAM for a host check against a
   double-precision DFT (check.py). Buffers: CFFT needs its input aligned to 4N words, RFFT to 2N. */
#include <math.h>
#include "driverlib.h"
#include "device.h"
#include "fpu32/fpu_cfft.h"
#include "fpu32/fpu_rfft.h"

#define NMAX 1024
#pragma DATA_SECTION(buf_a, "fftbuf_a")
#pragma DATA_ALIGN(buf_a, 4096)
float buf_a[2 * NMAX];
#pragma DATA_SECTION(buf_b, "fftbuf_b")
float buf_b[2 * NMAX];
float coef[NMAX];

volatile unsigned long r_magic, r_sysclk, r_overhead;
volatile unsigned long r_cfft256, r_cfft1024, r_rfft256, r_rfft1024;
volatile unsigned long r_cfft256_out, r_cfft1024_out;   /* address of each result buffer */
float out_cfft256[2 * 256];       /* copies of results for the host check */
float out_rfft256[256];
CFFT_F32_STRUCT cfft;
RFFT_F32_STRUCT rfft;

static inline unsigned long cyc(void) { return 0xFFFFFFFFUL - CPUTimer_getTimerCount(CPUTIMER1_BASE); }
__attribute__((noinline)) void bench_done(void) { for (;;) { __asm(" NOP"); } }

/* Deterministic test signal written straight into the FFT input (not timed): two tones plus a
   step in the real part, one tone in the imaginary part. complex=0 writes the real part only. */
static void gen(float *x, int n, int complex)
{
    int i;
    for (i = 0; i < n; i++) {
        float t = (float)i / (float)n;
        float re = sinf(6.2831853f * 5.0f * t) + 0.5f * cosf(6.2831853f * 37.0f * t) + (i < n / 3 ? 0.25f : -0.25f);
        if (complex) { x[2 * i] = re; x[2 * i + 1] = 0.3f * sinf(6.2831853f * 11.0f * t); } else x[i] = re;
    }
}

static unsigned long time_cfft(int stages, float **res)
{
    int n = 1 << stages, p; unsigned long best = 0xFFFFFFFFUL;
    cfft.InPtr = buf_a; cfft.OutPtr = buf_b; cfft.Stages = stages; cfft.FFTSize = n; cfft.CoefPtr = coef;
    CFFT_f32_sincostable(&cfft);
    for (p = 0; p < 5; p++) {
        gen(buf_a, n, 1);
        unsigned long t0 = cyc(); CFFT_f32(&cfft); unsigned long t = cyc() - t0;
        if (t < best) best = t;
    }
    *res = cfft.CurrentInPtr;    /* TI: the result is where CurrentInPtr points */
    return best;
}

static unsigned long time_rfft(int stages)
{
    int n = 1 << stages, p; unsigned long best = 0xFFFFFFFFUL;
    rfft.InBuf = buf_a; rfft.OutBuf = buf_b; rfft.CosSinBuf = coef; rfft.FFTSize = n; rfft.FFTStages = stages; rfft.MagBuf = 0; rfft.PhaseBuf = 0;
    RFFT_f32_sincostable(&rfft);
    for (p = 0; p < 5; p++) {
        gen(buf_a, n, 0);
        unsigned long t0 = cyc(); RFFT_f32(&rfft); unsigned long t = cyc() - t0;
        if (t < best) best = t;
    }
    return best;
}

void main(void)
{
    float *res; int i;
    Device_init();
    r_sysclk = SysCtl_getClock(DEVICE_OSCSRC_FREQ);
    CPUTimer_stopTimer(CPUTIMER1_BASE);
    CPUTimer_setPeriod(CPUTIMER1_BASE, 0xFFFFFFFFUL);
    CPUTimer_setPreScaler(CPUTIMER1_BASE, 0);
    CPUTimer_reloadTimerCounter(CPUTIMER1_BASE);
    CPUTimer_startTimer(CPUTIMER1_BASE);
    { unsigned long a = cyc(); unsigned long b = cyc(); r_overhead = b - a; }

    r_cfft256 = time_cfft(8, &res);
    for (i = 0; i < 512; i++) out_cfft256[i] = res[i];
    r_rfft256 = time_rfft(8);
    for (i = 0; i < 256; i++) out_rfft256[i] = buf_b[i];
#ifndef RFFT_LAST
    r_rfft1024 = time_rfft(10);
    r_cfft1024 = time_cfft(10, &res);     /* result stays where res points, read by the host */
    r_cfft1024_out = (unsigned long)res;
#else                                     /* check build: RFFT 1024 last, its result stays in buf_b */
    r_cfft1024 = time_cfft(10, &res);
    r_rfft1024 = time_rfft(10);
#endif
    r_magic = 0xC0DE0003UL;
    bench_done();
}

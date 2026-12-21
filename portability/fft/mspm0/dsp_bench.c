/*
 * CMSIS-DSP benchmarks for the LP-MSPM0L1306 (Cortex-M0+, no DSP extension, no FPU).
 * Library: the SDK's prebuilt arm_cortexM0l_math.a (CMSIS-DSP, TI Arm Clang build).
 * Each test: fill the input (not timed), time only the DSP call, best of 5, then compare the last
 * output with the double-precision reference in vectors.h (made with numpy, gen_vectors.py).
 * Set f32 (-DONLY_F32): the 256-point complex float FFT alone, software float (no FPU), against the
 * reference the CC2340R5 run used (cc2340r5/bench/tests/fft/vectors_f32.h, gen_f32.py).
 * One 2,048-byte work buffer is shared by every test, so the biggest transform sets the RAM use.
 */
#include <string.h>
#include "arm_math.h"
#include "arm_const_structs.h"
#include "dsp_bench.h"
#include "vectors.h"
#ifdef ONLY_F32
#include "vectors_f32.h"
#endif

#ifdef HOST
static uint64_t host_clock;
static inline uint64_t bench_cycles(void) { return host_clock += 7; }
#else
#include "../../irq-latency/bench_timer.h"
#endif

volatile dsp_result_t dsp_result;

static int32_t work[512];                    /* 2,048 bytes, shared */
#define W15 ((q15_t *)work)
#define W31 ((q31_t *)work)
#define WF ((float32_t *)work)

static uint32_t rng;
static inline uint32_t xs(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static void fill15(q15_t *p, uint32_t n, uint32_t seed) { rng = seed; for (uint32_t i = 0; i < n; i++) p[i] = (q15_t)(((xs() >> 16) & 0x7FFF) - 16384); }
static __attribute__((unused)) void fillf(float32_t *p, uint32_t n, uint32_t seed) { rng = seed; for (uint32_t i = 0; i < n; i++) p[i] = (float32_t)((int32_t)((xs() >> 16) & 0x7FFF) - 16384) / 32768.0f; }
static __attribute__((unused)) void fill31(q31_t *p, uint32_t n, uint32_t seed) { rng = seed; for (uint32_t i = 0; i < n; i++) p[i] = (q31_t)xs() >> 1; }

static uint32_t err16(const q15_t *a, const int16_t *ref, uint32_t n)
{
    uint32_t m = 0;
    for (uint32_t i = 0; i < n; i++) { int32_t d = (int32_t)a[i] - ref[i]; if (d < 0) d = -d; if ((uint32_t)d > m) m = d; }
    return m;
}
static __attribute__((unused)) uint32_t err32(const q31_t *a, const int32_t *ref, uint32_t n)
{
    uint32_t m = 0;
    for (uint32_t i = 0; i < n; i++) { int64_t d = (int64_t)a[i] - ref[i]; if (d < 0) d = -d; if ((uint64_t)d > m) m = (uint32_t)d; }
    return m;
}

/* Time one call: statement S, best of 5. */
#define TIME5(PREP, CALL, best)                                  \
    do { (best) = 0xFFFFFFFFu;                                   \
        for (int rep_ = 0; rep_ < 5; rep_++) {                   \
            PREP;                                                \
            uint64_t t0_ = bench_cycles();                       \
            CALL;                                                \
            uint64_t t1_ = bench_cycles();                       \
            uint32_t d_ = (uint32_t)(t1_ - t0_);                 \
            if (d_ < (best)) (best) = d_;                        \
        } } while (0)

static void put(int i, uint32_t cyc, uint32_t err)
{
    dsp_result.row[i].cycles = cyc - dsp_result.overhead;
    dsp_result.row[i].maxerr = err;
}

#define CFFT_Q15(IDX, N)                                                              \
    do { uint32_t b_;                                                                 \
        TIME5(fill15(W15, 2 * (N), 0x1001 + (N)),                                     \
              arm_cfft_q15(&arm_cfft_sR_q15_len##N, W15, 0, 1), b_);                  \
        put(IDX, b_, err16(W15, ref_cfft_q15_##N, 2 * (N))); } while (0)

void dsp_run_all(void)
{
    uint32_t b;
#ifndef HOST
    bench_timer_start();
#endif
    dsp_result.n_tests = N_TESTS;

    /* Cost of the timer reads themselves, so it can be removed. */
    b = 0xFFFFFFFFu;
    for (int r = 0; r < 5; r++) { uint64_t t0 = bench_cycles(); uint64_t t1 = bench_cycles(); uint32_t d = (uint32_t)(t1 - t0); if (d < b) b = d; }
    dsp_result.overhead = b;

#if defined(ONLY_F32)
    /* 10: complex FFT f32, 256 points (all 2,048 bytes), the same input and check as the CC2340R5 */
    {
        float m = 0;
        TIME5(fillf(WF, 512, 0x1001 + 256), arm_cfft_f32(&arm_cfft_sR_f32_len256, WF, 0, 1), b);
        for (int i = 0; i < 512; i++) { float d = WF[i] - ref_cfft_f32_256[i]; if (d < 0) d = -d; if (d > m) m = d; }
        put(10, b, (uint32_t)(m / REF_CFFT_F32_256_MAXABS * 1e9f));
    }
#elif !defined(ONLY_RFFT)
    /* 0..3: complex FFT q15 */
    CFFT_Q15(0, 64);
    CFFT_Q15(1, 128);
    CFFT_Q15(2, 256);
    CFFT_Q15(3, 512);

#endif
#if defined(ONLY_F32)
#elif defined(ONLY_RFFT)
    /* 4: real FFT q15, 256 points. Input N words (modified by the call), output 2N words. */
    {
        arm_rfft_instance_q15 S;
        arm_rfft_init_256_q15(&S, 0, 1);
        TIME5(fill15(W15, 256, 0x2002), arm_rfft_q15(&S, W15, W15 + 256), b);
        put(4, b, err16(W15 + 256, ref_rfft_q15_256, 512));
    }

#else
    /* 5: FIR q15, 32 taps, 64-sample block */
    {
        arm_fir_instance_q15 S;
        q15_t state[32 + 64 - 1];
        q15_t *in = W15, *out = W15 + 64;
        TIME5((fill15(in, 64, 0x3003), arm_fir_init_q15(&S, 32, (q15_t *)fir_coef_q15, state, 64)),
              arm_fir_q15(&S, in, out, 64), b);
        put(5, b, err16(out, ref_fir_q15, 64));
    }

    /* 6: biquad cascade DF1 q15, 2 stages, 64 samples. Coefficients q2.14, postShift 1. */
    {
        arm_biquad_casd_df1_inst_q15 S;
        q15_t state[4 * 2];
        q15_t *in = W15, *out = W15 + 64;
        TIME5((fill15(in, 64, 0x4004), arm_biquad_cascade_df1_init_q15(&S, 2, (q15_t *)biq_coef_q15, state, 1)),
              arm_biquad_cascade_df1_q15(&S, in, out, 64), b);
        put(6, b, err16(out, ref_biq_q15, 64));
    }

    /* 7: dot product q15, 256 elements, 64-bit result */
    {
        q63_t res = 0;
        q15_t *a = W15, *c = W15 + 256;
        TIME5((fill15(a, 256, 0x5005), fill15(c, 256, 0x6006)), arm_dot_prod_q15(a, c, 256, &res), b);
        int64_t d = res - ref_dot_q15; if (d < 0) d = -d;
        put(7, b, (uint32_t)d);
    }

    /* 8, 9: complex FFT q31 at 128 and 256 points (256 points uses all 2,048 bytes) */
    {
        TIME5(fill31(W31, 256, 0x7007 + 128), arm_cfft_q31(&arm_cfft_sR_q31_len128, W31, 0, 1), b);
        put(8, b, err32(W31, ref_cfft_q31_128, 256));
        TIME5(fill31(W31, 512, 0x7007 + 256), arm_cfft_q31(&arm_cfft_sR_q31_len256, W31, 0, 1), b);
        put(9, b, err32(W31, ref_cfft_q31_256, 512));
    }
#endif
}

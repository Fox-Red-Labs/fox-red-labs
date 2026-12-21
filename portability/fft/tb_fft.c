/*
 * CMSIS-DSP on the CC2340R5 and CC1354P10, reported on the serial port.
 * Same tests, inputs and checks as mspm0l1306/bench/dsp/dsp_bench.c (its README states the method):
 * fill the input (not timed), time only the DSP call, best of 5, subtract the cost of two back-to-back
 * timer reads, then compare the output with the double-precision numpy reference
 * (mspm0l1306/bench/dsp/vectors.h, gen_vectors.py; f32 reference here in vectors_f32.h, gen_f32.py).
 * Libraries: CC2340R5 (Cortex-M0+) links the prebuilt arm_cortexM0l_math.a from TI's MSPM0 SDK, the
 * library TI's cmsis_dsp_fft_q15 example uses on the same core; CC1354P10 (Cortex-M33F) links the
 * prebuilt arm_cortexM33_math.a from TI's MSPM33 SDK (hard float, single precision, DSP extension).
 * Neither SimpleLink SDK ships CMSIS-DSP.
 * R lines: R,dsp,<test>,<cycles>,<ok|FAIL>,maxerr=<LSB or relative error x1e9>
 * mac_c_code is the error the same test shows on the Mac with the CMSIS-DSP C sources (host check, as on the
 * MSPM0L1306, whose board errors matched it exactly). ok means the error is within the bound in the note
 * (q15: 16 LSB, q31: 64 LSB, dot product: exact, f32: 1e-5 of full scale).
 */
#include <string.h>
#include "arm_math.h"
#include "arm_const_structs.h"
#include "tb.h"
#include "vectors.h"
#include "vectors_f32.h"

static int32_t work[1024];  /* 4,096 bytes, shared by every test */
#define W15 ((q15_t *)work)
#define W31 ((q31_t *)work)
#define WF ((float32_t *)work)

static uint32_t overhead;
static uint32_t rng;
static inline uint32_t xs(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static void fill15(q15_t *p, uint32_t n, uint32_t seed) { rng = seed; for (uint32_t i = 0; i < n; i++) p[i] = (q15_t)(((xs() >> 16) & 0x7FFF) - 16384); }
static void fill31(q31_t *p, uint32_t n, uint32_t seed) { rng = seed; for (uint32_t i = 0; i < n; i++) p[i] = (q31_t)xs() >> 1; }
static void fillf(float32_t *p, uint32_t n, uint32_t seed) { rng = seed; for (uint32_t i = 0; i < n; i++) p[i] = (float32_t)((int32_t)((xs() >> 16) & 0x7FFF) - 16384) / 32768.0f; }

static uint32_t err16(const q15_t *a, const int16_t *ref, uint32_t n)
{
	uint32_t m = 0;
	for (uint32_t i = 0; i < n; i++) { int32_t d = (int32_t)a[i] - ref[i]; if (d < 0) d = -d; if ((uint32_t)d > m) m = (uint32_t)d; }
	return m;
}
static uint32_t err32(const q31_t *a, const int32_t *ref, uint32_t n)
{
	uint32_t m = 0;
	for (uint32_t i = 0; i < n; i++) { int64_t d = (int64_t)a[i] - ref[i]; if (d < 0) d = -d; if ((uint64_t)d > m) m = (uint32_t)d; }
	return m;
}

#define TIME5(PREP, CALL, best)                                  \
	do { (best) = 0xFFFFFFFFu;                               \
		for (int rep_ = 0; rep_ < 5; rep_++) {           \
			PREP;                                    \
			uint64_t t0_ = tb_now();                 \
			CALL;                                    \
			uint64_t t1_ = tb_now();                 \
			uint32_t d_ = (uint32_t)(t1_ - t0_);     \
			if (d_ < (best)) (best) = d_;            \
		} } while (0)

static void put(const char *test, uint32_t cyc, uint32_t err, uint32_t bound, uint32_t mac, const char *unit)
{
	TB_NOTE(nt);
	tb_ns(&nt, "maxerr="); tb_nu(&nt, err); tb_ns(&nt, unit);
	tb_ns(&nt, ";mac_c_code="); tb_nu(&nt, mac);
	tb_ns(&nt, ";bound="); tb_nu(&nt, bound);
	tb_ns(&nt, ";net_of_timer_read");
	tb_result("dsp", test, cyc - overhead, err <= bound, nt.b);
}

#define CFFT_Q15(N, MAC)                                                                   \
	do { uint32_t b_;                                                             \
		TIME5(fill15(W15, 2 * (N), 0x1001 + (N)),                             \
		      arm_cfft_q15(&arm_cfft_sR_q15_len##N, W15, 0, 1), b_);          \
		put("cfft_q15_" #N, b_, err16(W15, ref_cfft_q15_##N, 2 * (N)), 16, MAC, "_lsb"); } while (0)

void *mainThread(void *arg)
{
	uint32_t b;
	(void)arg;
	tb_start("fft");
#if defined(DeviceFamily_CC13X4) || defined(DeviceFamily_CC27XX) || defined(DeviceFamily_CC27XXX10)
	tb_info("cmsis_dsp", "arm_cortexM33_math.a from mspm33_sdk_1_04_00_00 (ticlang m33 hard float)");
#else
	tb_info("cmsis_dsp", "arm_cortexM0l_math.a from mspm0_sdk_2_11_00_07 (ticlang m0p)");
#endif
	b = 0xFFFFFFFFu;
	for (int r = 0; r < 5; r++) { uint64_t t0 = tb_now(); uint64_t t1 = tb_now(); uint32_t d = (uint32_t)(t1 - t0); if (d < b) b = d; }
	overhead = b;
	tb_info("timer_overhead", "%lu,cycles of two back-to-back timer reads; subtracted from every row", (unsigned long)overhead);

	CFFT_Q15(64, 4);
	CFFT_Q15(128, 10);
	CFFT_Q15(256, 6);
	CFFT_Q15(512, 12);
	{
		arm_rfft_instance_q15 S;
		arm_rfft_init_256_q15(&S, 0, 1);
		TIME5(fill15(W15, 256, 0x2002), arm_rfft_q15(&S, W15, W15 + 256), b);
		put("rfft_q15_256", b, err16(W15 + 256, ref_rfft_q15_256, 512), 16, 9, "_lsb");
	}
	{
		arm_fir_instance_q15 S;
		q15_t state[32 + 64 - 1];
		q15_t *in = W15, *out = W15 + 64;
		TIME5((fill15(in, 64, 0x3003), arm_fir_init_q15(&S, 32, (q15_t *)fir_coef_q15, state, 64)),
		      arm_fir_q15(&S, in, out, 64), b);
		put("fir_q15_32x64", b, err16(out, ref_fir_q15, 64), 16, 1, "_lsb");
	}
	{
		arm_biquad_casd_df1_inst_q15 S;
		q15_t state[4 * 2];
		q15_t *in = W15, *out = W15 + 64;
		TIME5((fill15(in, 64, 0x4004), arm_biquad_cascade_df1_init_q15(&S, 2, (q15_t *)biq_coef_q15, state, 1)),
		      arm_biquad_cascade_df1_q15(&S, in, out, 64), b);
		put("biquad_q15_2x64", b, err16(out, ref_biq_q15, 64), 16, 5, "_lsb");
	}
	{
		q63_t res = 0;
		q15_t *a = W15, *c = W15 + 256;
		TIME5((fill15(a, 256, 0x5005), fill15(c, 256, 0x6006)), arm_dot_prod_q15(a, c, 256, &res), b);
		int64_t d = res - ref_dot_q15; if (d < 0) d = -d;
		put("dot_q15_256", b, (uint32_t)d, 0, 0, "_lsb");
	}
	TIME5(fill31(W31, 256, 0x7007 + 128), arm_cfft_q31(&arm_cfft_sR_q31_len128, W31, 0, 1), b);
	put("cfft_q31_128", b, err32(W31, ref_cfft_q31_128, 256), 64, 19, "_lsb");
	TIME5(fill31(W31, 512, 0x7007 + 256), arm_cfft_q31(&arm_cfft_sR_q31_len256, W31, 0, 1), b);
	put("cfft_q31_256", b, err32(W31, ref_cfft_q31_256, 512), 64, 12, "_lsb");
	{
		/* f32: hardware FPU on the CC1354P10; software float (TI Arm Clang runtime) on the CC2340R5 */
		float m = 0;
		TIME5(fillf(WF, 512, 0x1001 + 256), arm_cfft_f32(&arm_cfft_sR_f32_len256, WF, 0, 1), b);
		for (int i = 0; i < 512; i++) { float d = WF[i] - ref_cfft_f32_256[i]; if (d < 0) d = -d; if (d > m) m = d; }
		put("cfft_f32_256", b, (uint32_t)(m / REF_CFFT_F32_256_MAXABS * 1e9f), 10000, 138, "_rel_x1e9");
	}
	tb_done();
}

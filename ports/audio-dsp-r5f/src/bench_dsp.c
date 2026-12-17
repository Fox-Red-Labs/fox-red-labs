/* Items 2 to 4: float biquad cascade (10 sections, 1/2/8 channels), float FIR (64/256/1024 taps), real FFT (256/1024/4096)
 * with CMSIS-DSP from the MCU+ SDK, block = 256 samples per channel at 48 kHz. PLACE is "ram" or "tcm" (set by the build). */
#include <stdint.h>
#include "arm_math.h"
#include "board.h"
#include "dsp_data.h"
#ifndef PLACE
#define PLACE "ram"
#endif
#define BLK 256
#define NSEC 10
static float pool[8192] BUF;                        /* 32 kB: all of BTCM in the "tcm" build */
static arm_biquad_cascade_df2T_instance_f32 bq[8];
static arm_fir_instance_f32 fir;
static arm_rfft_fast_instance_f32 rf;

/* ---- biquad ---- */
static int bq_ch;
static float *bq_in, *bq_out;
static void bq_pre(void *a) { (void)a; memcpy(bq_in, d_x, bq_ch * BLK * sizeof(float)); }
static void bq_fn(void *a) { (void)a; for (int c = 0; c < bq_ch; c++) arm_biquad_cascade_df2T_f32(&bq[c], bq_in + c * BLK, bq_out + c * BLK, BLK); }
static void run_biquad(int ch) {
  char nm[24]; snprintf(nm, sizeof nm, "biq10_ch%d", ch);
  bq_ch = ch; bq_in = pool; bq_out = pool + 2048;
  float *bq_state = pool + 4096; memset(bq_state, 0, 8 * 2 * NSEC * sizeof(float));
  for (int c = 0; c < 8; c++) arm_biquad_cascade_df2T_init_f32(&bq[c], NSEC, d_sos, bq_state + c * 2 * NSEC);
  bq_pre(0); bq_fn(0);                                   /* first block, state zero: the checked output */
  dump_words(nm, (const uint32_t *)bq_out, ch * BLK);
  bench_run(nm, PLACE, 3, 40, bq_pre, bq_fn, 0);
}

/* ---- FIR ---- */
static float *fr_in, *fr_out;
static void fr_pre(void *a) { (void)a; memcpy(fr_in, d_x, BLK * sizeof(float)); }
static void fr_fn(void *a) { (void)a; arm_fir_f32(&fir, fr_in, fr_out, BLK); }
static void run_fir(int taps) {
  char nm[24]; snprintf(nm, sizeof nm, "fir%d", taps);
  const float *h = taps == 64 ? d_fir64 : taps == 256 ? d_fir256 : d_fir1024;
  fr_in = pool; fr_out = pool + 256; float *coef = pool + 512, *st = pool + 512 + 1024;
  memcpy(coef, h, taps * sizeof(float)); memset(st, 0, (taps + BLK - 1) * sizeof(float));
  arm_fir_init_f32(&fir, taps, coef, st, BLK);
  fr_pre(0); fr_fn(0);
  dump_words(nm, (const uint32_t *)fr_out, BLK);
  bench_run(nm, PLACE, 3, 40, fr_pre, fr_fn, 0);
}

/* ---- real FFT ---- */
static int ff_n; static float *ff_in, *ff_out;
static void ff_pre(void *a) { (void)a; memcpy(ff_in, d_xf, ff_n * sizeof(float)); }
static void ff_fn(void *a) { (void)a; arm_rfft_fast_f32(&rf, ff_in, ff_out, 0); }
static void run_fft(int n) {
  char nm[24]; snprintf(nm, sizeof nm, "rfft%d", n);
  ff_n = n; ff_in = pool; ff_out = pool + n;
  if (arm_rfft_fast_init_f32(&rf, n) != ARM_MATH_SUCCESS) { SAY("ERR fft init %d\n", n); return; }
  ff_pre(0); ff_fn(0);
  dump_words(nm, (const uint32_t *)ff_out, n);
  bench_run(nm, PLACE, 3, 40, ff_pre, ff_fn, 0);
}

int main(void) {
  board_init("dsp-" PLACE);
  board_calibrate();
  run_biquad(1); run_biquad(2); run_biquad(8);
  run_fir(64); run_fir(256); run_fir(1024);
  run_fft(256); run_fft(1024); run_fft(4096);
  board_done();
  return 0;
}

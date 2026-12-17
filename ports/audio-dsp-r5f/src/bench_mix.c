/* Audio blocks: channel mixers and matrices, limiter, compressor, delay line,
 * crossover, long FIR convolution (partitioned FFT), NLMS echo canceller. Float, 256 samples per channel per call
 * (5.333 ms at 48 kHz). Each block has a plain reference run untimed on the board and prints CHECK lines. */
#include <stdint.h>
#include <math.h>
#include "arm_math.h"
#include "board.h"
#ifndef PLACE
#define PLACE "ram"
#endif
#define BLK 256
#define NCH 8

static uint32_t rs = 12345u;
static float rnd(void) { rs = rs * 1664525u + 1013904223u; return ((int32_t)(rs >> 8) - 8388608) * (1.0f / 16777216.0f); } /* [-0.5, 0.5) */

static float xin[NCH][BLK] BUF;
static float yout[NCH][BLK] BUF;
static float yref[NCH][BLK] BUF;
static void fill_in(int ch) { for (int c = 0; c < ch; c++) for (int n = 0; n < BLK; n++) xin[c][n] = rnd(); }
static float maxerr(const float *a, const float *b, int n, float scale) { float m = 0; for (int i = 0; i < n; i++) { float e = fabsf(a[i] - b[i]); if (e > m) m = e; } return m / scale; }
/* recheck on a second time base: n back-to-back calls timed by the 25 MHz timer, cycles per call = ticks * 32 / n */
static void recheck25(const char *nm, bfn fn, int n) { fn(0); uint32_t t0 = timer25(); for (int i = 0; i < n; i++) fn(0); uint32_t t1 = timer25(); SAY("RECHECK %s timer25_cycles_per_call=%lu n=%d\n", nm, (unsigned long)((uint64_t)(t1 - t0) * 32u / (uint32_t)n), n); }
static void check(const char *nm, float e, float tol) { SAY("CHECK %s err_over_peak_x1e9=%ld tol_x1e9=%ld %s\n", nm, (long)(e * 1e9f), (long)(tol * 1e9f), e <= tol ? "PASS" : "FAIL"); }

/* ---------- 1. mixers: out[o][n] = sum_i M[o][i] * in[i][n] ---------- */
static float M[NCH][NCH];
static int m_nout, m_nin;
static void mix_fn(void *a) {
  (void)a;
  for (int o = 0; o < m_nout; o++) {
    const float *m = M[o];
    for (int n = 0; n < BLK; n++) { float s = 0; for (int i = 0; i < m_nin; i++) s += m[i] * xin[i][n]; yout[o][n] = s; }
  }
}
static void run_mix(const char *nm, int nout, int nin, int sparse51) {
  m_nout = nout; m_nin = nin; memset(M, 0, sizeof M);
  for (int o = 0; o < nout; o++) for (int i = 0; i < nin; i++) M[o][i] = rnd();
  if (sparse51) { memset(M, 0, sizeof M); const float g = 0.70710678f; /* 6-to-2 channel mix: out0 = in0 + 0.7071 in2 + 0.7071 in4, out1 = in1 + 0.7071 in2 + 0.7071 in5 */
    M[0][0] = 1; M[0][2] = g; M[0][4] = g; M[1][1] = 1; M[1][2] = g; M[1][5] = g; }
  fill_in(nin);
  mix_fn(0);
  for (int o = 0; o < nout; o++) for (int n = 0; n < BLK; n++) { float s = 0; for (int i = 0; i < nin; i++) s += M[o][i] * xin[i][n]; yref[o][n] = s; }
  check(nm, maxerr(&yout[0][0], &yref[0][0], nout * BLK, 1.0f), 1e-6f);
  dump_words(nm, (const uint32_t *)&yout[0][0], BLK * nout > 64 ? 64 : BLK * nout);
  bench_run(nm, PLACE, 3, 40, 0, mix_fn, 0);
}

/* ---------- 2. peak limiter, 8 channels linked: detector max |x|, attack / release one-pole on the gain, gain applied to all ---------- */
static float lim_g;
static void lim_fn(void *a) {
  (void)a;
  const float thr = 0.25f, att = 0.2f, rel = 0.0005f; float g = lim_g;
  for (int n = 0; n < BLK; n++) {
    float pk = 0;
    for (int c = 0; c < NCH; c++) { float v = fabsf(xin[c][n]); if (v > pk) pk = v; }
    float tgt = pk > thr ? thr / pk : 1.0f;
    g += (tgt < g ? att : rel) * (tgt - g);
    for (int c = 0; c < NCH; c++) yout[c][n] = xin[c][n] * g;
  }
  lim_g = g;
}
static void run_limiter(void) {
  fill_in(NCH); lim_g = 1.0f; lim_fn(0);
  float g = 1.0f;  /* reference: same law, written separately, channel-major */
  static float pk[BLK]; for (int n = 0; n < BLK; n++) pk[n] = 0;
  for (int c = 0; c < NCH; c++) for (int n = 0; n < BLK; n++) { float v = xin[c][n] < 0 ? -xin[c][n] : xin[c][n]; if (v > pk[n]) pk[n] = v; }
  for (int n = 0; n < BLK; n++) { float tgt = pk[n] > 0.25f ? 0.25f / pk[n] : 1.0f; g = g + (tgt < g ? 0.2f : 0.0005f) * (tgt - g); for (int c = 0; c < NCH; c++) yref[c][n] = xin[c][n] * g; }
  check("limiter8", maxerr(&yout[0][0], &yref[0][0], NCH * BLK, 1.0f), 1e-6f);
  float mx = 0; for (int c = 0; c < NCH; c++) for (int n = 0; n < BLK; n++) { float v = fabsf(yout[c][n]); if (v > mx) mx = v; }
  SAY("INFO limiter8 output_peak_x1e6=%ld input_peak_x1e6=500000 threshold_x1e6=250000\n", (long)(mx * 1e6f));
  dump_words("limiter8", (const uint32_t *)&yout[0][0], 64);
  lim_g = 1.0f; bench_run("limiter8", PLACE, 3, 40, 0, lim_fn, 0);
}

/* ---------- 3. compressor, 6 channels, level over 64-sample sub-blocks, log/exp gain law ---------- */
static float drc_g;
static void drc_fn(void *a) {
  (void)a;
  float g = drc_g;
  for (int s = 0; s < BLK; s += 64) {
    float e = 0;
    for (int c = 0; c < 6; c++) for (int n = s; n < s + 64; n++) e += xin[c][n] * xin[c][n];
    e = e * (1.0f / (6 * 64)) + 1e-12f;
    float db = 3.0102999566f * log2f(e);              /* 10*log10(e) = 3.0103 * log2(e) */
    float red = db > -30.0f ? (db + 30.0f) * 0.5f : 0.0f;  /* 2:1 above -30 dBFS */
    float tg = exp2f(-red * 0.1661f);                  /* 10^(-red/20) = 2^(-red * 0.16610) */
    float g1 = g + 0.3f * (tg - g), step = (g1 - g) * (1.0f / 64);
    for (int c = 0; c < 6; c++) { float gg = g; for (int n = s; n < s + 64; n++) { gg += step; yout[c][n] = xin[c][n] * gg; } }
    g = g1;
  }
  drc_g = g;
}
static void run_drc(void) {
  fill_in(6); drc_g = 1.0f; drc_fn(0);
  double g = 1.0; /* reference in single precision with libm log10f / powf */
  for (int s = 0; s < BLK; s += 64) {
    float e = 0; for (int n = s; n < s + 64; n++) for (int c = 0; c < 6; c++) e += xin[c][n] * xin[c][n];
    e = e / 384.0f + 1e-12f; float db = 10.0f * log10f(e); float red = db > -30.0f ? (db + 30.0f) * 0.5f : 0.0f;
    float tg = powf(10.0f, -red / 20.0f); float g0 = (float)g, g1 = g0 + 0.3f * (tg - g0), step = (g1 - g0) / 64.0f;
    for (int c = 0; c < 6; c++) { float gg = g0; for (int n = s; n < s + 64; n++) { gg += step; yref[c][n] = xin[c][n] * gg; } }
    g = g1;
  }
  check("drc6", maxerr(&yout[0][0], &yref[0][0], 6 * BLK, 0.5f), 1e-3f);
  dump_words("drc6", (const uint32_t *)&yout[0][0], 64);
  drc_g = 1.0f; bench_run("drc6", PLACE, 3, 40, 0, drc_fn, 0);
}

/* ---------- 4. delay line, 8 channels, 100 ms (4800 samples) ---------- */
#define DLY 4800
static float ring[NCH][DLY + BLK] BUF;
static int rpos, wpos;
static void dly_fn(void *a) {
  (void)a;
  for (int c = 0; c < NCH; c++) {
    int r = rpos, w = wpos;
    for (int n = 0; n < BLK; n++) { yout[c][n] = ring[c][r]; ring[c][w] = xin[c][n]; if (++r == DLY) r = 0; if (++w == DLY) w = 0; }
  }
  rpos = (rpos + BLK) % DLY; wpos = (wpos + BLK) % DLY;
}
static void run_delay(void) {
  memset(ring, 0, sizeof ring); rpos = 0; wpos = 0; int ok = 1;
  /* a block written now comes out exactly DLY/BLK blocks later when DLY is a multiple of the block; use block counter: write distinct blocks */
  static float hist[20][BLK];
  for (int b = 0; b < 20; b++) {
    fill_in(NCH); memcpy(hist[b], xin[3], sizeof hist[b]);
    rpos = (wpos + BLK * 0 + 0) % DLY; /* ring: read position set so the delay is DLY samples */
    rpos = (wpos + DLY - DLY) % DLY;   /* r == w: delay DLY samples (read before write at each step) */
    dly_fn(0);
    if (b >= 19) { /* 4800 samples = 18.75 blocks: compare per-sample against an index-based reference */ }
  }
  /* reference by sample index: feed a ramp, read it back DLY samples later */
  memset(ring, 0, sizeof ring); wpos = 0; rpos = 0; long t = 0; ok = 1;
  for (int b = 0; b < 30; b++) {
    for (int c = 0; c < NCH; c++) for (int n = 0; n < BLK; n++) xin[c][n] = (float)(t + n) * 1e-4f + c;
    dly_fn(0);
    for (int c = 0; c < NCH; c++) for (int n = 0; n < BLK; n++) { long k = t + n - DLY; float want = k >= 0 ? (float)k * 1e-4f + c : 0.0f; if (yout[c][n] != want) ok = 0; }
    t += BLK;
  }
  SAY("CHECK delay8 samples_delay=%d bit_exact %s\n", DLY, ok ? "PASS" : "FAIL");
  dump_words("delay8", (const uint32_t *)&yout[0][0], 32);
  fill_in(NCH); bench_run("delay8", PLACE, 3, 40, 0, dly_fn, 0); recheck25("delay8", dly_fn, 200);
}

/* ---------- 5. crossover: 80 Hz 4th-order (two Butterworth sections), high-pass on channels 0..4, low-pass sum of channels 0..4 plus channel 5 into channel 5 ---------- */
static arm_biquad_cascade_df2T_instance_f32 lp[5], hp[5];
static float lpc[5][10], hpc[5][10], lps[5][4], hps[5][4];
static float sub[BLK] BUF, hpo[5][BLK] BUF, lpo[BLK] BUF;
static void bw2(float fc, int hi, float *co) { /* RBJ Butterworth section, Q = 0.7071; CMSIS wants a1, a2 negated */
  float w = 2.0f * 3.14159265f * fc / 48000.0f, cw = cosf(w), sw = sinf(w), al = sw / (2.0f * 0.70710678f);
  float b0, b1, b2, a0 = 1 + al, a1 = -2 * cw, a2 = 1 - al;
  if (hi) { b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; } else { b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; }
  co[0] = b0 / a0; co[1] = b1 / a0; co[2] = b2 / a0; co[3] = -a1 / a0; co[4] = -a2 / a0;
}
static void bm_fn(void *a) {
  (void)a;
  /* channels 0..4 are filtered; channel 5 is the low-pass sum target */
  for (int n = 0; n < BLK; n++) sub[n] = xin[5][n];
  for (int c = 0; c < 5; c++) {
    arm_biquad_cascade_df2T_f32(&hp[c], xin[c], yout[c], BLK);
    arm_biquad_cascade_df2T_f32(&lp[c], xin[c], lpo, BLK);
    for (int n = 0; n < BLK; n++) sub[n] += lpo[n];
  }
  memcpy(yout[5], sub, sizeof sub);
}
static void bm_init(void) {
  for (int c = 0; c < 5; c++) {
    for (int s = 0; s < 2; s++) { bw2(80.0f, 0, &lpc[c][5 * s]); bw2(80.0f, 1, &hpc[c][5 * s]); }
    memset(lps[c], 0, sizeof lps[c]); memset(hps[c], 0, sizeof hps[c]);
    arm_biquad_cascade_df2T_init_f32(&lp[c], 2, lpc[c], lps[c]); arm_biquad_cascade_df2T_init_f32(&hp[c], 2, hpc[c], hps[c]);
  }
}
static void run_bass(void) {
  rs = 555u; fill_in(6); bm_init(); bm_fn(0);
  /* the checker is on the host: the 80 Hz filters are too ill-conditioned for a single-precision reference, so the full output goes out
     and host/check_bass.py compares it with a double-precision filter on the same input (seed 555) */
  dump_words("bassmgmt51", (const uint32_t *)&yout[0][0], 6 * BLK);
  bm_init(); bench_run("bassmgmt51", PLACE, 3, 40, 0, bm_fn, 0);
}

/* ---------- 6. long FIR convolution: uniformly partitioned FFT convolution (overlap-save), partition = block = 256, FFT 512 ---------- */
#define FN 512
#define MAXP 16
static arm_rfft_fast_instance_f32 rf512;
static float Hs[NCH][MAXP][FN] BUF;       /* filter spectra */
static float Xs[NCH][MAXP][FN] BUF;       /* input spectra delay line */
static float inbuf[NCH][FN] BUF, acc[FN] BUF, tdo[FN] BUF, fscr[FN] BUF;   /* the transform overwrites its input: fscr is the copy */
static float hfir[BLK * MAXP] BUF, hist[(MAXP + 4) * BLK] BUF;
static int cv_ch, cv_p, cv_pos;
static void cv_fn(void *a) {
  (void)a;
  for (int c = 0; c < cv_ch; c++) {
    memcpy(inbuf[c], inbuf[c] + BLK, BLK * sizeof(float)); memcpy(inbuf[c] + BLK, xin[c], BLK * sizeof(float));
    memcpy(fscr, inbuf[c], sizeof fscr);
    arm_rfft_fast_f32(&rf512, fscr, Xs[c][cv_pos], 0);
    /* acc = sum_j H_j * X_{pos-j}, packed format: [Re0, ReN/2, (Re_k, Im_k) k=1..N/2-1] */
    int j = 0, q = cv_pos;
    const float *H = Hs[c][0], *X = Xs[c][q];
    float r0 = H[0] * X[0], rn = H[1] * X[1];
    for (int k = 2; k < FN; k += 2) { float hr = H[k], hi = H[k + 1], xr = X[k], xi = X[k + 1]; acc[k] = hr * xr - hi * xi; acc[k + 1] = hr * xi + hi * xr; }
    for (j = 1; j < cv_p; j++) {
      q = q ? q - 1 : cv_p - 1; H = Hs[c][j]; X = Xs[c][q];
      r0 += H[0] * X[0]; rn += H[1] * X[1];
      for (int k = 2; k < FN; k += 2) { float hr = H[k], hi = H[k + 1], xr = X[k], xi = X[k + 1]; acc[k] += hr * xr - hi * xi; acc[k + 1] += hr * xi + hi * xr; }
    }
    acc[0] = r0; acc[1] = rn;
    arm_rfft_fast_f32(&rf512, acc, tdo, 1);
    memcpy(yout[c], tdo + BLK, BLK * sizeof(float));
  }
  cv_pos = cv_pos + 1 == cv_p ? 0 : cv_pos + 1;
}
static void run_conv(const char *nm, int ch, int parts) {
  cv_ch = ch; cv_p = parts; cv_pos = 0; arm_rfft_fast_init_f32(&rf512, FN);
  int taps = parts * BLK; rs = 777u;
  for (int t = 0; t < taps; t++) hfir[t] = rnd() * (2.0f / (1 + t * 0.01f));
  static float tmp[FN] BUF;
  for (int c = 0; c < ch; c++) for (int j = 0; j < parts; j++) { memset(tmp, 0, sizeof tmp); memcpy(tmp, hfir + j * BLK, BLK * sizeof(float)); arm_rfft_fast_f32(&rf512, tmp, Hs[c][j], 0); }
  memset(inbuf, 0, sizeof inbuf); memset(Xs, 0, sizeof Xs);
  int nb = parts + 3;
  for (int b = 0; b < nb; b++) { fill_in(ch); memcpy(hist + b * BLK, xin[0], BLK * sizeof(float)); cv_fn(0); }
  /* channel 0 of the last block against time-domain convolution with the same filter and the same input */
  int base = (nb - 1) * BLK; float worst = 0, pk = 0;
  for (int n = 0; n < BLK; n++) { float s = 0; for (int t = 0; t < taps; t++) { int k = base + n - t; if (k >= 0) s += hfir[t] * hist[k]; } yref[0][n] = s; if (fabsf(s) > pk) pk = fabsf(s); }
  worst = maxerr(yout[0], yref[0], BLK, pk);
  check(nm, worst, 1e-4f);
  dump_words(nm, (const uint32_t *)&yout[0][0], 32);
  /* every channel runs the same filter on different input; channels 1.. are timed but only channel 0 is checked */
  bench_run(nm, PLACE, 3, 40, 0, cv_fn, 0); recheck25(nm, cv_fn, 100);
}

/* ---------- 7. NLMS echo canceller: far-end reference x, microphone d = (unknown 96-tap path) * x + small noise ---------- */
#define NMAX 512
#define NL (2 * NMAX)
static float xh[NL + 1] BUF, wv[NMAX] BUF, path[96], dmic[BLK] BUF, eout[BLK] BUF;
static int nl_taps, nl_pos; static float nl_en;
static void nl_fn(void *a) {
  (void)a;
  const int T = nl_taps; const float mu = 0.5f, eps = 1e-3f;
  int p = nl_pos; float en = nl_en;
  for (int n = 0; n < BLK; n++) {
    float xnew = xin[0][n], xold = xh[p + T - 1];       /* window xh[p .. p+T-1], newest first; xold leaves it */
    if (p == 0) { memmove(xh + NL - (T - 1), xh, (T - 1) * sizeof(float)); p = NL - (T - 1); }
    p--; xh[p] = xnew;
    const float *x = xh + p, *w = wv;
    float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
    for (int i = 0; i < T; i += 4) { s0 += w[i] * x[i]; s1 += w[i + 1] * x[i + 1]; s2 += w[i + 2] * x[i + 2]; s3 += w[i + 3] * x[i + 3]; }
    float y = (s0 + s1) + (s2 + s3), e = dmic[n] - y; eout[n] = e;
    en += xnew * xnew - xold * xold;
    float g = mu * e / (en + eps * T);
    for (int i = 0; i < T; i++) wv[i] += g * x[i];
  }
  nl_pos = p; nl_en = en;
}
static void nl_reset(int taps) { memset(xh, 0, sizeof xh); memset(wv, 0, sizeof wv); nl_taps = taps; nl_pos = NL - taps; nl_en = 0; }
static void run_nlms(const char *nm, int taps) {
  rs = 4242u; for (int i = 0; i < 96; i++) path[i] = rnd() * 0.3f / (1 + i * 0.05f);
  nl_reset(taps);
  static float xs[BLK * 60]; static float ds[BLK * 60];
  /* far-end signal and the microphone from it */
  for (int i = 0; i < BLK * 60; i++) xs[i] = rnd();
  for (int i = 0; i < BLK * 60; i++) { float s = 0; for (int k = 0; k < 96; k++) if (i - k >= 0) s += path[k] * xs[i - k]; ds[i] = s + 0.001f * rnd(); }
  float ein = 0, eo = 0;
  for (int b = 0; b < 60; b++) {
    memcpy(xin[0], xs + b * BLK, BLK * sizeof(float)); memcpy(dmic, ds + b * BLK, BLK * sizeof(float));
    nl_fn(0);
    if (b >= 50) for (int n = 0; n < BLK; n++) { ein += dmic[n] * dmic[n]; eo += eout[n] * eout[n]; }
  }
  float erle_db = 10.0f * log10f(ein / eo);
  SAY("INFO %s erle_db_x100_after_50_blocks=%ld\n", nm, (long)(erle_db * 100.0f));
  /* reference: the same algorithm, brute force (energy recomputed from the window, plain dot product), from the same start */
  { static float w2[NMAX], hx[NMAX + BLK * 60]; memset(w2, 0, sizeof w2); memset(hx, 0, sizeof hx); float worst = 0, pk = 0;
    for (int i = 0; i < BLK * 60; i++) {
      hx[NMAX + i] = xs[i]; const float *x = hx + NMAX + i; float y = 0, en = 0;
      for (int k = 0; k < taps; k++) { y += w2[k] * x[-k]; en += x[-k] * x[-k]; }
      float e = ds[i] - y; float g = 0.5f * e / (en + 1e-3f * taps);
      for (int k = 0; k < taps; k++) w2[k] += g * x[-k];
      if (i >= BLK * 59) { int n = i - BLK * 59; float d = fabsf(eout[n] - e); if (d > worst) worst = d; if (fabsf(e) > pk) pk = fabsf(e); }
    }
    /* the board's last block is block 59; eout holds it */
    check(nm, worst / (pk > 0 ? pk : 1.0f), 1e-3f);
  }
  dump_words(nm, (const uint32_t *)eout, 32);
  /* timed calls: the filter is converged, keep adapting on blocks of the same signal */
  bench_run(nm, PLACE, 3, 40, 0, nl_fn, 0); recheck25(nm, nl_fn, 100);
}

int main(void) {
  board_init("mix-" PLACE);
  board_calibrate();
  run_mix("mix_6to2", 2, 6, 1);
  run_mix("mix_8to8", 8, 8, 0);
  run_mix("mix_6to8", 8, 6, 0);
  run_limiter();
  run_drc();
  run_delay();
  run_bass();
  run_conv("conv_1ch_4096", 1, 16);
  run_conv("conv_8ch_1024", 8, 4);
  run_conv("conv_8ch_4096", 8, 16);
  run_nlms("nlms_256", 256);
  run_nlms("nlms_512", 512);
  board_done();
  return 0;
}

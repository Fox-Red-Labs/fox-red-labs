/* Item 5: SpeexDSP 1.2.1 resampler (48 to 16 kHz, quality 5, mono, 16-bit in and out) and echo canceller (200 ms tail = 9600 taps,
 * 480-sample frames = 10 ms at 48 kHz, 16-bit in and out), as in the host reference. SPX_FIXED selects the fixed-point build.
 * Placement: code, data and heap in cached RAM (OCSRAM). One frame per call, 60 frames (0.6 s of the host reference clips). */
#include <stdint.h>
#include <stdlib.h>
#include "board.h"
#include <speex/speex_echo.h>
#include <speex/speex_resampler.h>
#include "speex_data.h"
#ifdef SPX_FIXED
#define VAR "fixed"
#define REF_AEC s_ref_aec_fixed
#define REF_RS s_ref_rs_fixed
#else
#define VAR "float"
#define REF_AEC s_ref_aec_float
#define REF_RS s_ref_rs_float
#endif
#define FR 480
#define NF 60
static uint32_t dt[NF];
static int16_t aec_out[NF * FR];
static int16_t rs_out[10000];

static void cmp16(const char *tag, const int16_t *y, const int16_t *r, int n) {
  int maxd = 0, nd = 0; uint64_t se = 0, sr = 0;
  for (int i = 0; i < n; i++) { int d = y[i] - r[i]; if (d < 0) d = -d; if (d > maxd) maxd = d; if (d) nd++; se += (uint64_t)(d * d); sr += (uint64_t)((int)r[i] * r[i]); }
  uint32_t cy = ~crc32_upd(0xFFFFFFFFu, y, n * 2), cr = ~crc32_upd(0xFFFFFFFFu, r, n * 2);
  SAY("CHK %s n=%d max_abs_diff_lsb=%d n_diff=%d sumsq_diff=%lu sumsq_ref=%lu crc_board=%08lx crc_ref=%08lx\n", tag, n, maxd, nd, (unsigned long)se, (unsigned long)sr, (unsigned long)cy, (unsigned long)cr);
}

static void run_resampler(void) {
  int err = 0;
  SpeexResamplerState *r = speex_resampler_init(1, 48000, 16000, 5, &err);
  if (!r) { SAY("ERR resampler init %d\n", err); return; }
  int tot = 0;
  for (int f = 0; f < NF; f++) {
    spx_uint32_t il = FR, ol = 400;
    uint32_t t0 = pmu();
    speex_resampler_process_int(r, 0, s_sp + f * FR, &il, rs_out + tot, &ol);
    dt[f] = pmu() - t0; tot += (int)ol;
  }
  SAY("INFO resampler_" VAR " out_samples=%d\n", tot);
  report_T("speex_resample_48to16_" VAR, "ram", dt, NF);
  cmp16("resample_" VAR, rs_out, REF_RS, tot < 9600 ? tot : 9600);
}

static void run_aec(void) {
  SpeexEchoState *st = speex_echo_state_init(FR, 9600);
  int fs = 48000; speex_echo_ctl(st, SPEEX_ECHO_SET_SAMPLING_RATE, &fs);
  for (int f = 0; f < NF; f++) {
    uint32_t t0 = pmu();
    speex_echo_cancellation(st, s_mic + f * FR, s_far + f * FR, aec_out + f * FR);
    dt[f] = pmu() - t0;
  }
  report_T("speex_aec_200ms_" VAR, "ram", dt, NF);
  cmp16("aec_" VAR, aec_out, REF_AEC, NF * FR);
  /* no destroy: free() on the bare-metal heap hangs after the canceller's large blocks; the process ends here anyway */
}

int main(void) {
  board_init("speex-" VAR);
  board_calibrate();
  run_resampler();
  run_aec();
  board_done();
  return 0;
}

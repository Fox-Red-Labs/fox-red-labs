/* Item 6: libebur128 1.2.6 loudness meter on a stereo block of 256 frames at 48 kHz, modes integrated loudness, loudness range,
 * sample peak and true peak (the same modes as the host reference). Input: a 1 kHz sine at -20 dBFS peak in both channels, 10 s
 * (1875 blocks). Every block is timed; the median is the result. At the end the integrated loudness, loudness range and peaks are printed.
 * Placement: code, data and heap in cached RAM (OCSRAM). Built for the board and (HOST_BUILD) for the Mac. */
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include "board.h"
#include "ebur128.h"
#include "ebur_data.h"
#ifndef EBUR_MODES
#define EBUR_MODES (EBUR128_MODE_I | EBUR128_MODE_SAMPLE_PEAK | EBUR128_MODE_TRUE_PEAK)   /* LRA (3 s window = 2.2 MB of doubles by estimate, not tried) left out as too large for the core's OCSRAM */
#endif
#ifdef EBUR_TRACE_ON
void ebur_trace(int line) { SAY("TRACE failing check at line %d of the trace copy (ebur128.c line - 1)\n", line); }
#endif
#define BLKF 256
#define NBLK 1875
#ifdef HOST_BUILD
char obuf[512];
#endif
static float blk[BLKF * 2];
static uint32_t dt[NBLK];

int main(void) {
#ifndef HOST_BUILD
  board_init("ebur");
  board_calibrate();
#endif
#ifdef EBUR_DEBUG
  { int ms[] = {EBUR128_MODE_M, EBUR128_MODE_I, EBUR128_MODE_I | EBUR128_MODE_SAMPLE_PEAK, EBUR128_MODE_I | EBUR128_MODE_TRUE_PEAK, EBUR128_MODE_M | EBUR128_MODE_TRUE_PEAK}; for (int i = 0; i < 5; i++) { ebur128_state *q = ebur128_init(2, 48000, ms[i]); SAY("DBG init mode %d -> %p\n", ms[i], (void *)q); if (q) ebur128_destroy(&q); } }
  { size_t szs[] = {1000, 100000, 300000, 307200, 400000, 450000}; for (int i = 0; i < 6; i++) { void *q = malloc(szs[i]); SAY("DBG malloc(%lu)=%p\n", (unsigned long)szs[i], q); free(q); } }
#endif
  ebur128_state *s = ebur128_init(2, 48000, EBUR_MODES);
  if (!s) {
    SAY("ERR init\n");
#ifndef HOST_BUILD
    board_done();
#endif
    return 1;
  }
  uint32_t ph = 0;
  for (int b = 0; b < NBLK; b++) {
    for (int i = 0; i < BLKF; i++) { float v = e_sine[ph]; blk[2 * i] = v; blk[2 * i + 1] = v; ph = ph == 47 ? 0 : ph + 1; }
    uint32_t t0 = pmu();
    ebur128_add_frames_float(s, blk, BLKF);
    dt[b] = pmu() - t0;
  }
  double li = 0, lra = 0, sp0 = 0, tp0 = 0, sp1 = 0, tp1 = 0;
  ebur128_loudness_global(s, &li); if (EBUR_MODES & EBUR128_MODE_LRA) ebur128_loudness_range(s, &lra);
  ebur128_sample_peak(s, 0, &sp0); ebur128_true_peak(s, 0, &tp0); ebur128_sample_peak(s, 1, &sp1); ebur128_true_peak(s, 1, &tp1);
  SAY("EBUR integrated_LUFS_x1000=%ld LRA_LU_x1000=%ld sample_peak_dBFS_x1000=%ld,%ld true_peak_dBTP_x1000=%ld,%ld\n", (long)floor(li * 1000 + 0.5), (long)floor(lra * 1000 + 0.5),
      (long)floor(20 * log10(sp0 + 1e-12) * 1000 + 0.5), (long)floor(20 * log10(sp1 + 1e-12) * 1000 + 0.5),
      (long)floor(20 * log10(tp0 + 1e-12) * 1000 + 0.5), (long)floor(20 * log10(tp1 + 1e-12) * 1000 + 0.5));
#ifndef HOST_BUILD
  uint32_t first = dt[0]; SAY("INFO ebur first_block_cycles=%lu\n", (unsigned long)first);
  report_T("ebur128_stereo256", "ram", dt, NBLK);
  ebur128_destroy(&s);
  board_done();
#endif
  return 0;
}

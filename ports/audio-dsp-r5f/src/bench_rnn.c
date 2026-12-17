/* RNNoise 0.2, small weight file (int8), one 480-sample frame (10 ms at 48 kHz) per call, 80 frames of a noisy speech-like clip.
 * Frames 0..59 are untimed (state warm-up), frames 30..79 are timed one by one with the PMU counter. */
#include <stdint.h>
#include <stdlib.h>
#include "board.h"
#include "rnnoise.h"
#include "rn_in.h"
#define FR 480
static short out16[RN_NF * FR] BUF;
static uint32_t d[RN_NF];
int main(void) {
  board_init("rnn-ram");
  board_calibrate();
  DenoiseState *st = rnnoise_create(NULL);
  if (!st) { SAY("ERR rnnoise_create failed\n"); board_done(); }
  static float fin[FR], fout[FR];
  float vad_sum = 0; uint32_t crc = 0xFFFFFFFFu;
  for (int f = 0; f < RN_NF; f++) {
    for (int i = 0; i < FR; i++) fin[i] = (float)rn_in[f * FR + i];
    __asm__ volatile("dsb; isb" ::: "memory");
    uint32_t t0 = pmu();
    float v = rnnoise_process_frame(st, fout, fin);
    uint32_t t1 = pmu();
    d[f] = t1 - t0; vad_sum += v;
    for (int i = 0; i < FR; i++) { float y = fout[i]; y = y > 32767.f ? 32767.f : y < -32768.f ? -32768.f : y; out16[f * FR + i] = (short)(y < 0 ? y - 0.5f : y + 0.5f); }
    if (f < 3 || f % 20 == 0) SAY("FRAME %d cycles=%lu vad_x1000=%ld\n", f, (unsigned long)d[f], (long)(v * 1000));
  }
  crc = crc32_upd(crc, out16, sizeof out16) ^ 0xFFFFFFFFu;
  SAY("INFO rnnoise_little frames=%d vad_sum_x1000=%ld out_crc=%08lx\n", RN_NF, (long)(vad_sum * 1000), (unsigned long)crc);
  report_T("rnnoise_little_frame", "ram", d + 30, RN_NF - 30);
  dump_s16("rnnoise_out_last40", out16 + (RN_NF - 40) * FR, 40 * FR);
  board_done();
  return 0;
}

#include <stdio.h>
#include <stdlib.h>
#include "rnnoise.h"
#include "../src/rn_in.h"
int main(void) {
  DenoiseState *st = rnnoise_create(NULL); float fin[480], fout[480]; static short o[RN_NF * 480]; double vs = 0;
  for (int f = 0; f < RN_NF; f++) {
    for (int i = 0; i < 480; i++) fin[i] = rn_in[f * 480 + i];
    vs += rnnoise_process_frame(st, fout, fin);
    for (int i = 0; i < 480; i++) { float y = fout[i]; y = y > 32767.f ? 32767.f : y < -32768.f ? -32768.f : y; o[f * 480 + i] = (short)(y < 0 ? y - 0.5f : y + 0.5f); }
  }
  fprintf(stderr, "vad_sum_x1000=%ld\n", (long)(vs * 1000));
  fwrite(o, 2, sizeof o / 2, stdout); return 0;
}

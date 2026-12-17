/* Item 7: Opus 1.5.2 decode, one 20 ms frame (960 samples per channel at 48 kHz = 16 million core cycles of budget) per call, 16-bit output.
 * OPUS_PORT_FIXED / OPUS_PORT_FLOAT choose the library build (config.h). Two clips of 50 packets each: stereo 96 kbit/s constant bit rate
 * (pink noise, full-band CELT) and mono 32 kbit/s constant bit rate (speech-like, voip, hybrid SILK+CELT).
 * Placement: code, data and stack in cached RAM (OCSRAM). Output is checked against the host decode of the same packets. */
#include <stdint.h>
#include "board.h"
#include "opus.h"
#include "opus_data.h"
#ifdef OPUS_PORT_FIXED
#define VAR "fixed"
#define REFS(n) op_##n##_ref_fixed32
#else
#define VAR "float"
#define REFS(n) op_##n##_ref_float
#endif
#define NP 50
static uint8_t dec_mem[65536] __attribute__((aligned(8)));
static int16_t out[NP * 960 * 2];
static uint32_t dt[NP];

static void run(const char *tag, int ch, const uint16_t *len, const uint8_t *pk, const int16_t *ref) {
  OpusDecoder *d = (OpusDecoder *)dec_mem;
  int sz = opus_decoder_get_size(ch);
  if (sz > (int)sizeof dec_mem || opus_decoder_init(d, 48000, ch) != OPUS_OK) { SAY("ERR opus init size=%d\n", sz); return; }
  int off = 0, bad = 0;
  for (int f = 0; f < NP; f++) {
    uint32_t t0 = pmu();
    int n = opus_decode(d, pk + off, len[f], out + f * 960 * ch, 960, 0);
    dt[f] = pmu() - t0;
    if (n != 960) bad++;
    off += len[f];
  }
  SAY("INFO opus_%s_%s decoder_bytes=%d bad_frames=%d first_frame_cycles=%lu\n", tag, VAR, sz, bad, (unsigned long)dt[0]);
  int n = NP * 960 * ch, maxd = 0, nd = 0; uint64_t se = 0, sr = 0;
  for (int i = 0; i < n; i++) { int e = out[i] - ref[i]; if (e < 0) e = -e; if (e > maxd) maxd = e; if (e) nd++; se += (uint64_t)(e * e); sr += (uint64_t)((int)ref[i] * ref[i]); }
  uint32_t cy = ~crc32_upd(0xFFFFFFFFu, out, n * 2), cr = ~crc32_upd(0xFFFFFFFFu, ref, n * 2);
  SAY("CHK opus_%s_%s n=%d max_abs_diff_lsb=%d n_diff=%d sumsq_diff=%lu sumsq_ref=%lu crc_board=%08lx crc_ref=%08lx\n", tag, VAR, n, maxd, nd, (unsigned long)se, (unsigned long)sr, (unsigned long)cy, (unsigned long)cr);
  char nm[40]; snprintf(nm, sizeof nm, "opus_dec_%s_%s", tag, VAR);
  report_T(nm, "ram", dt, NP);
}

int main(void) {
  board_init("opus-" VAR);
  board_calibrate();
  run("st96k", 2, op_st_len, op_st_pk, REFS(st));
  run("mono32k", 1, op_mono_len, op_mono_pk, REFS(mono));
  board_done();
  return 0;
}

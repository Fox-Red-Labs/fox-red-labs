/* Host tool for the Opus clips: "enc <app: audio|voip> <channels> <kbps> <in.s16> <out.pkts> <frames>" encodes 20 ms frames, constant bit rate, complexity 10;
 * "dec <channels> <in.pkts> <out.s16>" decodes them. Packet file: per packet a 16-bit little-endian length then the bytes. Built with the float or fixed library. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "opus.h"
int main(int argc, char **argv) {
  if (!strcmp(argv[1], "enc")) {
    int app = !strcmp(argv[2], "voip") ? OPUS_APPLICATION_VOIP : OPUS_APPLICATION_AUDIO, ch = atoi(argv[3]), kbps = atoi(argv[4]), nf = atoi(argv[7]), err;
    OpusEncoder *e = opus_encoder_create(48000, ch, app, &err);
    opus_encoder_ctl(e, OPUS_SET_BITRATE(kbps * 1000)); opus_encoder_ctl(e, OPUS_SET_VBR(0)); opus_encoder_ctl(e, OPUS_SET_COMPLEXITY(10));
    FILE *fi = fopen(argv[5], "rb"), *fo = fopen(argv[6], "wb"); static short pcm[960 * 2]; unsigned char pk[1500]; int tot = 0;
    for (int f = 0; f < nf; f++) {
      if (fread(pcm, 2 * ch, 960, fi) != 960) break;
      int n = opus_encode(e, pcm, 960, pk, 1500); if (n < 0) { fprintf(stderr, "encode error %d\n", n); return 1; }
      unsigned short l = (unsigned short)n; fwrite(&l, 2, 1, fo); fwrite(pk, 1, n, fo); tot += n;
    }
    fprintf(stderr, "encoded %d bytes\n", tot); return 0;
  }
  int ch = atoi(argv[2]), err; OpusDecoder *d = opus_decoder_create(48000, ch, &err);
  FILE *fi = fopen(argv[3], "rb"), *fo = fopen(argv[4], "wb"); static short pcm[960 * 2]; unsigned char pk[1500]; unsigned short l;
  while (fread(&l, 2, 1, fi) == 1) { fread(pk, 1, l, fi); int n = opus_decode(d, pk, l, pcm, 960, 0); if (n != 960) { fprintf(stderr, "decode error %d\n", n); return 1; } fwrite(pcm, 2 * ch, 960, fo); }
  return 0;
}

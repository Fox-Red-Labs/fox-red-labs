// Mac reference: runs the same runner (board/speex_run.c) over a raw 16-bit mono clip.
//   speex_ref <wb 0|1> <quality> <complexity> <vbr> <in.raw> <packets.out> <pcm.out> [max frames]
// packets.out: per frame one length byte then the packet. pcm.out: decoded 16-bit samples. Prints "frames N bytes B enc_state E dec_state D".
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "speex_run.h"
int main(int argc, char **argv) {
    if (argc < 8) return 2;
    spxr_cfg_t c = { atoi(argv[1]), atoi(argv[2]), atoi(argv[3]), atoi(argv[4]) };
    int maxf = argc > 8 ? atoi(argv[8]) : 1 << 30;
    spxr_info_t in;
    if (spxr_open(&c, &in)) return 3;
    FILE *f = fopen(argv[5], "rb"), *fp = fopen(argv[6], "wb"), *fo = fopen(argv[7], "wb");
    if (!f || !fp || !fo) return 4;
    int16_t x[640], y[640]; uint8_t p[200];
    int frames = 0; long bytes = 0;
    while (frames < maxf && fread(x, 2, in.frame, f) == (size_t)in.frame) {
        int n = spxr_encode(x, p, sizeof p);
        if (n <= 0) return 5;
        fputc(n, fp); fwrite(p, 1, n, fp);
        if (spxr_decode(p, n, y)) return 6;
        fwrite(y, 2, in.frame, fo);
        frames++; bytes += n;
    }
    printf("frames %d bytes %ld enc_state %d dec_state %d\n", frames, bytes, in.enc_bytes, in.dec_bytes);
    return 0;
}

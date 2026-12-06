// Mac reference build of the same runner as the board (board/ft8_run.c): reads raw little-endian int16 samples and prints
// the decoded messages; or encodes a message to its 79 tones.
//   ft8_ref decode <samples.raw>     -> one line per message: freq_hz time_s score|text   (floats printed exactly, %.9g)
//   ft8_ref encode "<text>"          -> 79 digits 0..7
//   ft8_ref info                     -> the monitor's sizes
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../board/ft8_run.h"


int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    if (!ft8r_init()) { fprintf(stderr, "init failed\n"); return 1; }
    ft8r_info_t in; ft8r_info(&in);
    if (!strcmp(argv[1], "info")) {
        printf("rate=%d block=%d nfft=%d bins=%d..%d (%d) blocks=%d osr=%dx%d waterfall=%u\n", in.rate, in.block_size, in.nfft,
               in.min_bin, in.max_bin, in.num_bins, in.max_blocks, in.time_osr, in.freq_osr, in.waterfall_bytes);
        return 0;
    }
    if (!strcmp(argv[1], "encode") && argc == 3) {
        uint8_t t[79];
        if (!ft8r_encode(argv[2], t)) { printf("ERR\n"); return 1; }
        for (int i = 0; i < 79; i++) putchar('0' + t[i]);
        putchar('\n');
        return 0;
    }
    if (!strcmp(argv[1], "decode") && argc == 3) {
        FILE* f = fopen(argv[2], "rb");
        if (!f) return 1;
        fseek(f, 0, SEEK_END); long n = ftell(f) / 2; fseek(f, 0, SEEK_SET);
        int16_t* s = malloc(n * 2);
        if (fread(s, 2, n, f) != (size_t)n) return 1;
        fclose(f);
        ft8r_slot_begin();
        for (long p = 0; p + in.block_size <= n; p += in.block_size) ft8r_block(s + p);
        int nc = ft8r_find();
        int nd = ft8r_decode();
        fprintf(stderr, "blocks=%d candidates=%d decoded=%d\n", ft8r_num_blocks(), nc, nd);
        for (int i = 0; i < nd; i++) {
            const ft8r_result_t* r = ft8r_result(i);
            printf("%.9g %.9g %d|%s\n", r->freq_hz, r->time_s, r->score, r->text);
        }
        return 0;
    }
    return 2;
}

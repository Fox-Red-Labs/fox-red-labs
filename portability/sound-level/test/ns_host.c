/*
 * Host harness. Makes a PDM stream from a sine with a 2nd-order sigma-delta modulator (double),
 * runs the chain, prints the mean of the levels after a settling time.
 *   ns_host tone <freq_hz> <amp_re_fs> <seconds> [dump.bin]   -> "level_db levels"   (NS_CHUNK=<bytes> sets the call size, default 288)
 *   NS_PCM=<gain> with "tone": the chain is fed through the PCM entry (ns_process_pcm96k) with the first stage's samples times gain
 *   ns_host file <pdm.bin> <loops>                            -> levels, one per line, from a looped file
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ns.h"

static ns_t st;

int main(int argc, char **argv)
{
    if (argc >= 5 && !strcmp(argv[1], "tone")) {
        double f = atof(argv[2]), amp = atof(argv[3]), secs = atof(argv[4]);
        size_t nbytes = (size_t)(secs * NS_FS_PDM / 8); nbytes -= nbytes % NS_PDM_HOP;
        uint8_t *pdm = malloc(nbytes);
        double i1 = 0, i2 = 0, w = 2 * M_PI * f / NS_FS_PDM;
        for (size_t n = 0; n < nbytes * 8; n++) {
            double x = amp * sin(w * (double)n);
            double y = i2 >= 0 ? 1.0 : -1.0;
            i1 += x - y; i2 += i1 - y;
            if ((n & 7) == 0) pdm[n >> 3] = 0;
            if (y > 0) pdm[n >> 3] |= (uint8_t)(0x80 >> (n & 7));
        }
        if (argc >= 6) { FILE *fo = fopen(argv[5], "wb"); fwrite(pdm, 1, nbytes, fo); fclose(fo); }
        ns_init(&st);
        double sum = 0; unsigned cnt = 0; uint32_t seen = 0;
        size_t chunk = getenv("NS_CHUNK") ? (size_t)atoi(getenv("NS_CHUNK")) : 288;   /* 288 = 1 ms, a DMA block */
        for (size_t off = 0; off < nbytes; off += chunk) {
            size_t take = nbytes - off < chunk ? nbytes - off : chunk;
            if (getenv("NS_PCM")) {
                static ns_t mic; static int mic_up; static int32_t pcm[1024];
                double gain = atof(getenv("NS_PCM"));
                if (!mic_up) { ns_init(&mic); mic_up = 1; }
                if (take > 3072) take = chunk = 3072;
                size_t n = ns_stage_cic(&mic, pdm + off, take, pcm);
                for (size_t i = 0; i < n; i++) pcm[i] = (int32_t)(pcm[i] * gain);
                ns_process_pcm96k(&st, pcm, n);
            } else
                ns_process(&st, pdm + off, take);
            if (st.levels != seen) {
                seen = st.levels;
                if (seen > 4) { sum += pow(10.0, st.level_cdb / 100.0); cnt++; }   /* skip 0.5 s of settling */
            }
        }
        printf("%.2f %u\n", cnt ? 10.0 * log10(sum / cnt) : -999.0, cnt);
        return 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "file")) {
        FILE *fi = fopen(argv[2], "rb"); if (!fi) return 2;
        static uint8_t buf[1 << 20]; size_t n = fread(buf, 1, sizeof buf, fi); fclose(fi);
        n -= n % NS_PDM_HOP;
        ns_init(&st);
        uint32_t seen = 0;
        for (int l = 0; l < atoi(argv[3]); l++) {
            for (size_t off = 0; off < n; off += NS_PDM_HOP) {       /* smallest call, so every level is seen */
                ns_process(&st, buf + off, NS_PDM_HOP);
                if (st.levels != seen) { seen = st.levels; printf("%d\n", st.level_cdb); }
            }
        }
        return 0;
    }
    fprintf(stderr, "usage\n");
    return 1;
}

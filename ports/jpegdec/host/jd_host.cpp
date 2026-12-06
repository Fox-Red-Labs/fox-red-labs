// Mac build of the same decoder and the same core: prints one line per (image, options) in the board's reply format, or dumps pixels for the Pillow comparison.
//   jd_host list                       -> all configurations, one line each
//   jd_host one <img> <opts> <pix>     -> one line
//   jd_host dump <img> <opts> <pix> <file>   -> raw pixels of the whole picture (w*h*bytes per pixel, row by row), after a header line
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "JPEGDEC.h"
#include "jd_core.h"
#include "jd_images.h"
extern void (*jd_tap)(JPEGDRAW *);
uint32_t jd_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t) (t.tv_sec * 1000000000ull + t.tv_nsec); }
static void line(int i, int opts, int pix, const jd_result *r)
{
    printf("R %s opts=%d pix=%d open=%d/%d rc=%d err=%d w=%d h=%d type=%d bpp=%d sub=%02x pixels=%u bytes=%u crc=%08x calls=%u\n", gImages[i].name, opts, pix,
           r->open_rc, r->open_err, r->rc, r->err, r->w, r->h, r->type, r->bpp, r->sub, r->pixels, r->bytes, r->crc, r->calls);
}
static uint8_t *gCanvas; static int gCW, gCH, gBpp;
static void tap(JPEGDRAW *d)
{
    int bpp = d->iBpp / 8;
    for (int y = 0; y < d->iHeight; y++) {
        int yy = d->y + y;
        for (int x = 0; x < d->iWidthUsed; x++) {
            int xx = d->x + x;
            if (xx < gCW && yy < gCH) memcpy(gCanvas + ((size_t) yy * gCW + xx) * bpp, (const uint8_t *) d->pPixels + ((size_t) y * d->iWidth + x) * bpp, bpp);
        }
    }
    gBpp = bpp;
}
int main(int argc, char **argv)
{
    jd_result r;
    if (argc >= 2 && !strcmp(argv[1], "list")) {
        static const int scales[] = { 0, 2, 4, 8 };
        for (int i = 0; i < N_IMAGES; i++)
            for (int s = 0; s < 4; s++) { jd_run(gImages[i].data, gImages[i].len, scales[s], 0, 1, &r); line(i, scales[s], 0, &r); }
        return 0;
    }
    if (argc >= 5 && (!strcmp(argv[1], "one") || !strcmp(argv[1], "dump"))) {
        int i = -1; for (int k = 0; k < N_IMAGES; k++) if (!strcmp(argv[2], gImages[k].name)) i = k;
        if (i < 0) return 2;
        int opts = atoi(argv[3]), pix = atoi(argv[4]);
        if (!strcmp(argv[1], "one")) { jd_run(gImages[i].data, gImages[i].len, opts, pix, 1, &r); line(i, opts, pix, &r); return 0; }
        // size the canvas from a first, counting run
        jd_run(gImages[i].data, gImages[i].len, opts, pix, 0, &r);
        int sh = (opts & 8) ? 3 : (opts & 4) ? 2 : (opts & 2) ? 1 : 0;
        gCW = (r.w + (1 << sh) - 1) >> sh; gCH = (r.h + (1 << sh) - 1) >> sh;
        gCanvas = (uint8_t *) calloc((size_t) gCW * gCH, 4);
        jd_tap = tap; jd_run(gImages[i].data, gImages[i].len, opts, pix, 1, &r); jd_tap = 0;
        FILE *f = fopen(argv[5], "wb"); fprintf(f, "%d %d %d\n", gCW, gCH, gBpp); fwrite(gCanvas, gBpp, (size_t) gCW * gCH, f); fclose(f);
        line(i, opts, pix, &r);
        return 0;
    }
    return 2;
}

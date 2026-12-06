// libspeex runner: one encoder and one decoder, 16-bit frames in, packets out, packets in, 16-bit frames out.
#include <stdlib.h>
#include <string.h>
#include <speex/speex.h>
#include "speex_run.h"

static int heap_now, heap_peak;
typedef struct { size_t n; size_t pad; } hdr_t;      // 16 bytes keeps the user block 8-aligned
void *spxr_calloc(size_t n) {
    hdr_t *h = (hdr_t *)calloc(1, n + sizeof(hdr_t));
    if (!h) return 0;
    h->n = n; heap_now += (int)n; if (heap_now > heap_peak) heap_peak = heap_now;
    return h + 1;
}
void spxr_free(void *p) { if (!p) return; hdr_t *h = (hdr_t *)p - 1; heap_now -= (int)h->n; free(h); }
void *spxr_realloc(void *p, size_t n) {
    void *q = spxr_calloc(n);
    if (q && p) { hdr_t *h = (hdr_t *)p - 1; memcpy(q, p, h->n < n ? h->n : n); spxr_free(p); }
    return q;
}
int spxr_heap_now(void) { return heap_now; }
int spxr_heap_peak(void) { return heap_peak; }

#ifndef SPXR_ENH
#define SPXR_ENH 1
#endif
static void *enc, *dec;
static SpeexBits ebits, dbits;
static int frame, opened;

static void close_all(void) {
    if (!opened) return;
    speex_encoder_destroy(enc); speex_decoder_destroy(dec);
    speex_bits_destroy(&ebits); speex_bits_destroy(&dbits);
    enc = dec = 0; opened = 0;
}

int spxr_open(const spxr_cfg_t *c, spxr_info_t *info) {
    close_all();
    heap_peak = heap_now;
    const SpeexMode *m = c->wb ? &speex_wb_mode : &speex_nb_mode;
    int b0 = heap_now;
    enc = speex_encoder_init(m);
    if (!enc) return 1;
    int b1 = heap_now;
    dec = speex_decoder_init(m);
    if (!dec) return 2;
    int b2 = heap_now;
    int v;
    v = c->quality; speex_encoder_ctl(enc, SPEEX_SET_QUALITY, &v);
    v = c->complexity; speex_encoder_ctl(enc, SPEEX_SET_COMPLEXITY, &v);
    v = c->vbr; speex_encoder_ctl(enc, SPEEX_SET_VBR, &v);
    v = SPXR_ENH; speex_decoder_ctl(dec, SPEEX_SET_ENH, &v);   // the decoder's perceptual enhancer (on, as in upstream's default)
    speex_encoder_ctl(enc, SPEEX_GET_FRAME_SIZE, &frame);
    speex_bits_init(&ebits); speex_bits_init(&dbits);
    opened = 1;
    if (info) { info->frame = frame; info->enc_bytes = b1 - b0; info->dec_bytes = b2 - b1; info->heap_now = heap_now; info->heap_peak = heap_peak; }
    return 0;
}

int spxr_encode(const int16_t *in, uint8_t *out, int maxout) {
    speex_bits_reset(&ebits);
    speex_encode_int(enc, (spx_int16_t *)in, &ebits);
    return speex_bits_write(&ebits, (char *)out, maxout);
}

int spxr_decode(const uint8_t *pkt, int n, int16_t *out) {
    speex_bits_read_from(&dbits, (char *)pkt, n);
    return speex_decode_int(dec, &dbits, out);
}

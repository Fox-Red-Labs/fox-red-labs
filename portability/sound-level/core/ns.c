#include "ns.h"
#include <math.h>
#include <string.h>

#define NS_BLOCK 96                      /* 96 kHz samples per inner block: 1 ms */

void ns_init(ns_t *s)
{
    memset(s, 0, sizeof(*s));
    /* A PDM stream of silence alternates 1 and 0; start the history there, not at all zeros. */
    memset(s->carry, 0xAA, sizeof(s->carry));
    for (int k = 0; k < NS_CIC_BYTES; k++) {
        for (int b = 0; b < 256; b++) {
            int32_t acc = 0;
            for (int i = 0; i < 8; i++) {
                int bit = (b >> (7 - i)) & 1;
                /* window byte 0 is the oldest; tap 0 weights the newest bit */
                int tap = NS_CIC_TAPS - 1 - (k * 8 + i);
                acc += bit ? ns_cic_taps[tap] : -ns_cic_taps[tap];
            }
            s->lut[k][b] = acc;
        }
    }
}

static inline int32_t cic_one(const ns_t *s, const uint8_t *w)
{
    int32_t acc = 0;
    for (int k = 0; k < NS_CIC_BYTES; k++) acc += s->lut[k][w[k]];
    return acc;
}

/* PDM bytes -> 96 kHz samples, full scale +-NS_CIC_GAIN. Returns nbytes / 3. */
size_t ns_stage_cic(ns_t *s, const uint8_t *pdm, size_t nbytes, int32_t *out)
{
    const size_t nc = sizeof(s->carry);
    size_t nout = nbytes / NS_PDM_HOP, i = 0;
    uint8_t tmp[2 * NS_CIC_BYTES];
    size_t head = nbytes < NS_CIC_BYTES ? nbytes : NS_CIC_BYTES;

    /* outputs whose window still reaches into the carried bytes */
    memcpy(tmp, s->carry, nc);
    memcpy(tmp + nc, pdm, head);
    for (; i < nout && i * NS_PDM_HOP + NS_PDM_HOP <= head && i * NS_PDM_HOP < nc; i++)
        out[i] = cic_one(s, tmp + i * NS_PDM_HOP);
    /* the rest read straight from the caller's buffer */
    for (; i < nout; i++)
        out[i] = cic_one(s, pdm + i * NS_PDM_HOP + NS_PDM_HOP - NS_CIC_BYTES);

    if (nbytes >= nc) {
        memcpy(s->carry, pdm + nbytes - nc, nc);
    } else {
        memmove(s->carry, s->carry + nbytes, nc - nbytes);
        memcpy(s->carry + nc - nbytes, pdm, nbytes);
    }
    return nout;
}

#ifdef NS_FLOAT
/* ------------------------------------------------------------------ float */
size_t ns_stage_fir(ns_t *s, const int32_t *in, size_t n, float *out)
{
    size_t no = 0;
    const float scale = 1.0f / (float)NS_CIC_GAIN;
    for (size_t i = 0; i < n; i++) {
        s->fir[s->fir_pos] = (float)in[i] * scale;
        s->fir_pos = (uint8_t)(s->fir_pos + 1 == NS_FIR_TAPS ? 0 : s->fir_pos + 1);
        s->phase ^= 1;
        if (s->phase) continue;
        float acc = 0.0f;
        unsigned p = s->fir_pos;                      /* oldest sample */
        for (unsigned k = 0; k < NS_FIR_TAPS; k++) {
            acc += ns_fir_f[k] * s->fir[p];
            p = (p + 1 == NS_FIR_TAPS) ? 0 : p + 1;
        }
        out[no++] = acc;
    }
    return no;
}

void ns_stage_aw(ns_t *s, float *buf, size_t n)
{
    for (int j = 0; j < 3; j++) {
        const float b0 = ns_sos_f[j][0], b1 = ns_sos_f[j][1], b2 = ns_sos_f[j][2];
        const float a1 = ns_sos_f[j][3], a2 = ns_sos_f[j][4];
        float z0 = s->z[j][0], z1 = s->z[j][1];
        for (size_t i = 0; i < n; i++) {              /* transposed direct form II */
            float x = buf[i];
            float y = b0 * x + z0;
            z0 = b1 * x - a1 * y + z1;
            z1 = b2 * x - a2 * y;
            buf[i] = y;
        }
        s->z[j][0] = z0; s->z[j][1] = z1;
    }
}

static void level_out(ns_t *s, float meansq)
{
    /* a full-scale sine has mean square 0.5: 0 dBFS */
    float db = 10.0f * log10f(meansq * 2.0f + 1e-20f) + NS_A_GAIN_DB + NS_CAL_DB;
    s->level_cdb = (int16_t)(db * 10.0f + (db >= 0 ? 0.5f : -0.5f));
    s->levels++;
}

unsigned ns_stage_level(ns_t *s, const float *buf, size_t n)
{
    unsigned made = 0;
    for (size_t i = 0; i < n; i++) {
        s->sumsq += buf[i] * buf[i];
        if (++s->n == NS_WINDOW) {
            level_out(s, s->sumsq / (float)NS_WINDOW);
            s->sumsq = 0.0f; s->n = 0; made++;
        }
    }
    return made;
}
typedef float ns_sample_t;
#else
/* ------------------------------------------------------------------ fixed */
#define NS_IN_SHIFT 4                    /* 96 kHz samples to +-20736 so 33 Q14 taps fit 32 bits */
typedef char ns_window_fits[(NS_WINDOW <= 16383) ? 1 : -1];
#define NS_AW_SHIFT 10                   /* biquad input scale: +-20736 << 10 = 2^24.3, 6 bits of headroom */

/* Folded symmetric FIR on a straight buffer: 17 multiplies per output. Any n; s->phase carries
 * the decimator phase between calls, so the output does not depend on how the caller chunks. */
size_t ns_stage_fir(ns_t *s, const int32_t *in, size_t n, int32_t *out)
{
    enum { H = NS_FIR_TAPS - 1, M = (NS_FIR_TAPS - 1) / 2 };
    int16_t w[H + NS_BLOCK];
    size_t no = 0;
    while (n) {
        size_t m = n > NS_BLOCK ? NS_BLOCK : n;
        memcpy(w, s->fir, sizeof(s->fir));
        for (size_t i = 0; i < m; i++) w[H + i] = (int16_t)((in[i] + (1 << (NS_IN_SHIFT - 1))) >> NS_IN_SHIFT);
        for (size_t i = s->phase ? 0 : 1; i < m; i += 2) {
            const int16_t *x = w + i;                 /* x[0] oldest, x[H] newest */
            int32_t acc = (int32_t)ns_fir_q14[M] * x[M];
            for (unsigned k = 0; k < M; k++) acc += (int32_t)ns_fir_q14[k] * (x[k] + x[H - k]);
            out[no++] = (acc + (1 << (14 - NS_AW_SHIFT - 1))) >> (14 - NS_AW_SHIFT);
        }
        s->phase = (uint8_t)((s->phase + m) & 1);
        memcpy(s->fir, w + m, sizeof(s->fir));
        in += m; n -= m;
    }
    return no;
}

/* floor((y * k) / 2^sh), exact, with two 16 x 16 multiplies; |y| < 2^29, k < 2^16, sh >= 16.
 * Relies on arithmetic right shift of negative values, which the Arm compilers and clang give. */
static inline int32_t mulk(int32_t y, uint32_t k, unsigned sh)
{
    int32_t hi = (y >> 16) * (int32_t)k;
    uint32_t lo = (uint32_t)(y & 0xFFFF) * k;
    return (hi + (int32_t)(lo >> 16)) >> (sh - 16);
}

void ns_stage_aw(ns_t *s, int32_t *buf, size_t n)
{
    for (int j = 0; j < 4; j++) {                     /* high-pass: y = x - x1 + y1 - k*y1 */
        const uint32_t k = ns_hp_k[j]; const unsigned sh = ns_hp_shift[j];
        int32_t x1 = s->x1[j], y1 = s->y1[j];
        for (size_t i = 0; i < n; i++) {
            int32_t x = buf[i];
            y1 = x - x1 + y1 - mulk(y1, k, sh);
            x1 = x; buf[i] = y1;
        }
        s->x1[j] = x1; s->y1[j] = y1;
    }
    for (int j = 4; j < 6; j++) {                     /* low-pass: y = g*(x + x1) + p*y1 */
        int32_t x1 = s->x1[j], y1 = s->y1[j];
        for (size_t i = 0; i < n; i++) {
            int32_t x = buf[i];
            y1 = mulk(x + x1, NS_LP_G, 16) + mulk(y1, NS_LP_P, 16);
            x1 = x; buf[i] = y1;
        }
        s->x1[j] = x1; s->y1[j] = y1;
    }
}

static void level_out(ns_t *s, uint64_t sumsq)
{
    /* sample scale: a full-scale sine peaks at (NS_CIC_GAIN >> NS_IN_SHIFT) << NS_AW_SHIFT */
    const float fs_pk = (float)(NS_CIC_GAIN >> NS_IN_SHIFT) * (float)(1 << NS_AW_SHIFT);
    float meansq = (float)sumsq / ((float)NS_WINDOW * fs_pk * fs_pk);
    float db = 10.0f * log10f(meansq * 2.0f + 1e-20f) + NS_A1_GAIN_DB + NS_CAL_DB;
    s->level_cdb = (int16_t)(db * 10.0f + (db >= 0 ? 0.5f : -0.5f));
    s->levels++;
}

unsigned ns_stage_level(ns_t *s, const int32_t *buf, size_t n)
{
    unsigned made = 0;
    for (size_t i = 0; i < n; i++) {
        /* exact square from three 16 x 16 multiplies. |v| is clamped to 2^25 (a full-scale sine peaks
         * at 2^24.3), so NS_WINDOW squares of at most 2^50 fit 64 bits for NS_WINDOW <= 16383. */
        uint32_t v = buf[i] < 0 ? 0u - (uint32_t)buf[i] : (uint32_t)buf[i];
        if (v > (1u << 25)) v = 1u << 25;
        uint32_t h = v >> 16, l = v & 0xFFFF;
        s->sumsq += ((uint64_t)(h * h) << 32) + ((uint64_t)(h * l) << 17) + (uint64_t)(l * l);
        if (++s->n == NS_WINDOW) {
            level_out(s, s->sumsq);
            s->sumsq = 0; s->n = 0; made++;
        }
    }
    return made;
}
typedef int32_t ns_sample_t;
#endif

unsigned ns_process(ns_t *s, const uint8_t *pdm, size_t nbytes)
{
    int32_t a[NS_BLOCK];
    ns_sample_t b[NS_BLOCK / 2 + 1];
    unsigned made = 0;
    while (nbytes >= NS_PDM_HOP) {
        size_t take = nbytes > NS_BLOCK * NS_PDM_HOP ? NS_BLOCK * NS_PDM_HOP : nbytes - nbytes % NS_PDM_HOP;
        size_t n96 = ns_stage_cic(s, pdm, take, a);
        size_t n48 = ns_stage_fir(s, a, n96, b);
        ns_stage_aw(s, b, n48);
        made += ns_stage_level(s, b, n48);
        pdm += take; nbytes -= take;
    }
    return made;
}

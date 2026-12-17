/* SPDX-License-Identifier: BSD-3-Clause */
/* scope: trigger logic, window extraction, decimation and framed output. See scope.h. No chip code. */
#include "scope.h"

int scope_init(scope_t *s, const uint16_t *ring, uint32_t cap, uint8_t nch, uint8_t bits)
{
    if (!s || !ring || cap < 2u || (cap & (cap - 1u)) || nch == 0u || nch > SCOPE_MAX_CH) return -1;
    s->ring = ring; s->cap = cap; s->mask = cap - 1u; s->nch = nch; s->bits = bits;
    s->state = SCOPE_IDLE; s->below = 0; s->armed_at = s->scanned = s->trig_frame = 0; s->frac_q8 = 0; s->prev = 0; s->overruns = 0;
    s->cfg.ch = 0; s->cfg.edge = SCOPE_RISING; s->cfg.level = 0; s->cfg.hyst = 0; s->cfg.pre = 0; s->cfg.post = 0;
    return 0;
}

int scope_arm(scope_t *s, uint32_t written, const scope_cfg_t *cfg)
{
    if (!cfg || cfg->ch >= s->nch || cfg->post == 0u || cfg->pre > s->cap || cfg->post > s->cap || cfg->pre + cfg->post > s->cap) return -1;
    s->cfg = *cfg;
    s->armed_at = s->scanned = written; s->below = 0; s->prev = 0; s->state = SCOPE_ARMED;
    return 0;
}

uint16_t scope_get(const scope_t *s, uint32_t frame, uint8_t ch)
{
    return s->ring[(frame & s->mask) * s->nch + ch];
}

uint8_t scope_scan(scope_t *s, uint32_t written)
{
    if (s->state != SCOPE_ARMED && s->state != SCOPE_POST) return s->state;
    if (written - s->scanned > s->cap - 1u) {       /* the producer lapped us: frames before written - cap + 1 are gone */
        s->overruns++;
        s->scanned = written - (s->cap - 1u);
        if (s->state == SCOPE_ARMED) { s->armed_at = s->scanned; s->below = 0; }
    }
    if (s->state == SCOPE_POST) {
        if (written - (s->trig_frame + s->cfg.post) < 0x80000000u) { s->scanned = s->trig_frame + s->cfg.post; s->state = SCOPE_DONE; }
        return s->state;
    }
    const uint32_t nch = s->nch, ch = s->cfg.ch, level = s->cfg.level, mask = s->mask;
    const uint32_t far = s->cfg.edge == SCOPE_RISING ? (level > s->cfg.hyst ? level - s->cfg.hyst : 0u)
                                                     : (level + s->cfg.hyst > 0xFFFFu ? 0xFFFFu : level + s->cfg.hyst);
    const uint16_t *r = s->ring + ch;
    uint32_t i = s->scanned, prev = s->prev;
    uint8_t below = s->below;
    const uint8_t rising = (s->cfg.edge == SCOPE_RISING);
    while (i != written) {
        uint32_t v = r[(i & mask) * nch];
        if (rising ? (v < far) : (v > far)) below = 1;
        else if (below && (rising ? (v >= level) : (v <= level))) {
            below = 0;
            if (i - s->armed_at >= s->cfg.pre) {      /* enough real frames before it */
                uint32_t num, den;
                if (i == s->armed_at) { num = 0; den = 1; }
                else if (rising) { num = level - prev; den = v - prev; }
                else { num = prev - level; den = prev - v; }
                uint32_t f = den ? (num * 256u) / den : 0u;
                s->frac_q8 = (uint8_t)(f > 255u ? 255u : f);
                s->trig_frame = i; s->state = SCOPE_POST;
                i++; prev = v;
                if (i - s->trig_frame >= s->cfg.post) s->state = SCOPE_DONE;
                break;
            }
        }
        prev = v; i++;
    }
    s->scanned = i; s->prev = (uint16_t)prev; s->below = below;
    if (s->state == SCOPE_POST && written - (s->trig_frame + s->cfg.post) < 0x80000000u) { s->scanned = s->trig_frame + s->cfg.post; s->state = SCOPE_DONE; }
    return s->state;
}

uint32_t scope_window_start(const scope_t *s) { return s->trig_frame - s->cfg.pre; }
uint32_t scope_window_len(const scope_t *s)   { return s->cfg.pre + s->cfg.post; }
int scope_window_valid(const scope_t *s, uint32_t written_now) { return (written_now - scope_window_start(s)) <= s->cap; }

uint32_t scope_decimate(const scope_t *s, uint32_t first, uint32_t nframes, uint16_t k, uint16_t *out)
{
    if (k == 0u) return 0;
    uint32_t nout = nframes / k;
    for (uint32_t o = 0; o < nout; o++) {
        for (uint32_t c = 0; c < s->nch; c++) {
            uint32_t sum = 0;
            for (uint32_t j = 0; j < k; j++) sum += scope_get(s, first + o * k + j, (uint8_t)c);
            out[o * s->nch + c] = (uint16_t)(k == 1u ? sum : (sum + k / 2u) / k);
        }
    }
    return nout;
}

uint16_t scope_crc16(const uint8_t *p, size_t n)
{
    uint16_t crc = 0xFFFFu;
    while (n--) {
        crc ^= (uint16_t)((uint16_t)*p++ << 8);
        for (int b = 0; b < 8; b++) crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u) : (uint16_t)(crc << 1);
    }
    return crc;
}

static size_t finish(uint8_t *out, size_t len)
{
    uint16_t crc = scope_crc16(out + 2, len - 2);
    out[len++] = (uint8_t)crc; out[len++] = (uint8_t)(crc >> 8);
    return len;
}

static size_t header(uint8_t *out, uint16_t seq, uint8_t nch, uint8_t nsamp, uint8_t flags, uint32_t idx, uint16_t drops)
{
    out[0] = SCOPE_SYNC0; out[1] = SCOPE_SYNC1; out[2] = (uint8_t)seq; out[3] = (uint8_t)(seq >> 8);
    out[4] = nch; out[5] = nsamp; out[6] = 1u; out[7] = flags;
    out[8] = (uint8_t)idx; out[9] = (uint8_t)(idx >> 8); out[10] = (uint8_t)(idx >> 16); out[11] = (uint8_t)(idx >> 24);
    out[12] = (uint8_t)drops; out[13] = (uint8_t)(drops >> 8);
    return SCOPE_HDR_BYTES;
}

size_t scope_pack_frame(uint8_t *out, uint16_t seq, uint8_t nch, uint8_t nsamp, uint8_t flags, uint32_t idx, uint16_t drops, const uint16_t *words)
{
    size_t n = header(out, seq, nch, nsamp, flags, idx, drops);
    size_t nw = (size_t)nch * nsamp;
    for (size_t i = 0; i < nw; i++) { out[n++] = (uint8_t)words[i]; out[n++] = (uint8_t)(words[i] >> 8); }
    return finish(out, n);
}

size_t scope_pack_desc(uint8_t *out, uint16_t seq, uint8_t nch, uint8_t bits, uint16_t decim, uint16_t trig_index, uint8_t frac_q8,
                       uint32_t rate_hz, uint16_t window_frames, uint8_t trig_ch, uint8_t edge)
{
    size_t n = header(out, seq, nch, 0u, SCOPE_F_DESC, 0u, 0u);
    for (uint8_t i = 0; i < nch; i++) out[n++] = SCOPE_T_U16;
    out[n++] = 1u;                                   /* mode: triggered */
    out[n++] = (uint8_t)decim; out[n++] = (uint8_t)(decim >> 8);
    out[n++] = (uint8_t)trig_index; out[n++] = (uint8_t)(trig_index >> 8);
    out[n++] = (uint8_t)rate_hz; out[n++] = (uint8_t)(rate_hz >> 8); out[n++] = (uint8_t)(rate_hz >> 16); out[n++] = (uint8_t)(rate_hz >> 24);
    out[n++] = bits; out[n++] = frac_q8;
    out[n++] = (uint8_t)window_frames; out[n++] = (uint8_t)(window_frames >> 8);
    out[n++] = trig_ch; out[n++] = edge;
    return finish(out, n);
}

int scope_send_capture(const scope_t *s, uint16_t decim, uint32_t rate_hz, uint16_t drops, uint16_t *seq, scope_put_fn put, void *ctx)
{
    if (s->state != SCOPE_DONE || decim == 0u) return -1;
    uint8_t buf[SCOPE_FRAME_MAX];
    uint16_t words[SCOPE_SEND_WORDS];
    uint32_t nout = scope_window_len(s) / decim, first = scope_window_start(s);
    uint32_t per = SCOPE_SEND_WORDS / s->nch, done = 0;
    int nframes = 0;
    size_t n = scope_pack_desc(buf, (*seq)++, s->nch, s->bits, decim, (uint16_t)(s->cfg.pre / decim), s->frac_q8, rate_hz, (uint16_t)nout,
                               s->cfg.ch, s->cfg.edge);
    if (put(ctx, buf, n) != 0) return -1;
    nframes++;
    while (done < nout) {
        uint32_t m = nout - done < per ? nout - done : per;
        scope_decimate(s, first + done * decim, m * decim, decim, words);
        n = scope_pack_frame(buf, (*seq)++, s->nch, (uint8_t)m, (uint8_t)(SCOPE_F_TRIG | (done + m == nout ? SCOPE_F_LAST : 0u)), done, drops, words);
        if (put(ctx, buf, n) != 0) return -1;
        done += m; nframes++;
    }
    return nframes;
}

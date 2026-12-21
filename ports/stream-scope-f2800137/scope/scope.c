/* SPDX-License-Identifier: BSD-3-Clause */
/* scope: see scope.h. No board code here: the UART write and the critical section come from the caller. */
#include "scope.h"

#define SC_FREE 0u
#define SC_TRIG 1u
#define SC_DESC_EVERY 256u      /* free run: send the descriptor again after this many frames, so a reader that joins late can decode */

/* ---------- internal functions ---------- */

static uint16_t crc_step(uint16_t crc, uint16_t b)
{
    uint16_t i;
    crc = (uint16_t)(crc ^ (uint16_t)((b & 0xFFu) << 8));
    for (i = 0; i < 8u; i++) {
        if (crc & 0x8000u) crc = (uint16_t)((uint16_t)(crc << 1) ^ 0x1021u);
        else               crc = (uint16_t)(crc << 1);
    }
    return crc;
}

uint16_t scope_crc16(const uint16_t *bytes, uint16_t n)
{
    uint16_t crc = 0xFFFFu, i;
    for (i = 0; i < n; i++) crc = crc_step(crc, bytes[i]);
    return crc;
}

static void put_byte(uint16_t *out, uint16_t *n, uint16_t v) { out[*n] = (uint16_t)(v & 0xFFu); (*n)++; }
static void put_word(uint16_t *out, uint16_t *n, uint16_t w)
{
    put_byte(out, n, w);
    put_byte(out, n, (uint16_t)(w >> 8));
}

static uint16_t put_header(uint16_t *out, uint16_t seq, uint16_t nch, uint16_t nsamp, uint16_t wps, uint16_t flags,
                           uint32_t idx, uint16_t drops)
{
    uint16_t n = 0;
    put_byte(out, &n, SCOPE_SYNC0);
    put_byte(out, &n, SCOPE_SYNC1);
    put_word(out, &n, seq);
    put_byte(out, &n, nch);
    put_byte(out, &n, nsamp);
    put_byte(out, &n, wps);
    put_byte(out, &n, flags);
    put_word(out, &n, (uint16_t)(idx & 0xFFFFu));
    put_word(out, &n, (uint16_t)(idx >> 16));
    put_word(out, &n, drops);
    return n;
}

static uint16_t put_crc(uint16_t *out, uint16_t n)
{
    uint16_t crc = scope_crc16(out + 2, (uint16_t)(n - 2u));
    put_word(out, &n, crc);
    return n;
}

uint16_t scope_pack_frame(uint16_t *out, uint16_t seq, uint16_t nch, uint16_t nsamp, uint16_t wps, uint16_t flags,
                          uint32_t idx, uint16_t drops, const uint16_t *payload_words, uint16_t payload_nwords)
{
    uint16_t n = put_header(out, seq, nch, nsamp, wps, flags, idx, drops), i;
    for (i = 0; i < payload_nwords; i++) put_word(out, &n, payload_words[i]);
    return put_crc(out, n);
}

/* ---------- set-up ---------- */

void scope_init(scope_t *s, uint16_t *ring, uint16_t ring_words, uint16_t *tx, uint16_t tx_words)
{
    uint16_t i;
    s->nch = 0; s->wps = 0;
    s->ring = ring; s->ring_words = ring_words; s->cap = 0;
    s->tx = tx; s->txcap = tx_words;
    s->decim = 1; s->mode = SC_FREE;
    s->trig_ch = 0; s->trig_edge = 0; s->pre = 0; s->post = 0; s->trig_level_i = 0; s->trig_level_f = 0.0f;
    s->state = SCOPE_IDLE; s->w = 0; s->r = 0; s->drops = 0; s->filled = 0;
    s->skip = 0; s->post_left = 0; s->have_prev = 0; s->prev_i = 0; s->prev_f = 0.0f;
    s->remain = 0; s->trig_idx = 0; s->seq = 0; s->tx_n = 0; s->tx_i = 0; s->desc_due = 0; s->frames_since_desc = 0;
    s->flush = 0; s->rearm = 0; s->last_pending = 0; s->tx_idx = 0; s->frames_sent = 0; s->user_n = 0;
    for (i = 0; i < SCOPE_MAX_CH; i++) { s->ch[i].ptr = 0; s->ch[i].type = 0; s->ch[i].words = 0; }
    /* samples per data frame: as many as the staging buffer allows, at most 255 */
    s->fr_samples = 1;
}

int scope_add(scope_t *s, const volatile void *p, uint16_t type)
{
    uint16_t words;
    if (s->nch >= SCOPE_MAX_CH || s->state != SCOPE_IDLE) return 1;
    if (type == SCOPE_T_U16 || type == SCOPE_T_S16) words = 1;
    else if (type == SCOPE_T_U32 || type == SCOPE_T_S32 || type == SCOPE_T_F32) words = 2;
    else return 2;
    s->ch[s->nch].ptr = (const volatile uint16_t *)p;
    s->ch[s->nch].type = type;
    s->ch[s->nch].words = words;
    s->wp[s->wps] = (const volatile uint16_t *)p;
    if (words == 2u) s->wp[s->wps + 1u] = (const volatile uint16_t *)p + 1;
    s->nch++;
    s->wps = (uint16_t)(s->wps + words);
    return 0;
}

/* sets up ring geometry and the frame size; call with interrupts disabled or the state IDLE */
static int prepare(scope_t *s, uint16_t decim)
{
    uint16_t per, fs;
    if (s->nch == 0) return 1;
    s->cap = (uint16_t)((s->ring_words / s->wps) * s->wps);
    if (s->cap < (uint16_t)(2u * s->wps)) return 2;
    if (s->txcap < (uint16_t)(SCOPE_HDR_BYTES + SCOPE_CRC_BYTES + 2u * s->wps)) return 3;
    per = (uint16_t)(2u * s->wps);
    fs = (uint16_t)((s->txcap - SCOPE_HDR_BYTES - SCOPE_CRC_BYTES) / per);
    if (fs > 255u) fs = 255u;
    s->fr_samples = fs;
    s->cap_samples = (uint16_t)(s->cap / s->wps);
    s->decim = (decim == 0u) ? 1u : decim;
    s->skip = 0;                                /* the first call after start stores a sample */
    s->w = 0; s->r = 0; s->drops = 0; s->filled = 0; s->have_prev = 0;
    s->remain = 0; s->tx_idx = 0; s->flush = 0; s->last_pending = 0; s->trig_idx = 0;
    s->desc_due = 1; s->frames_since_desc = 0;
    return 0;
}

void scope_start(scope_t *s, uint16_t decim)
{
    uint16_t sv = scope_cs_enter();
    s->state = SCOPE_IDLE;
    s->tx_n = 0; s->tx_i = 0;
    if (prepare(s, decim) == 0) { s->mode = SC_FREE; s->rearm = 0; s->state = SCOPE_RUN; }
    scope_cs_exit(sv);
}

static int arm_common(scope_t *s, uint16_t decim, uint16_t trig_ch, uint16_t edge, uint16_t pre, uint16_t post, uint16_t rearm)
{
    int rc;
    uint16_t sv = scope_cs_enter();
    s->state = SCOPE_IDLE;
    s->tx_n = 0; s->tx_i = 0;
    rc = prepare(s, decim);
    if (rc == 0 && trig_ch >= s->nch) rc = 4;
    if (rc == 0 && (uint32_t)pre + 1u + post > (uint32_t)s->cap_samples) rc = 5;
    if (rc == 0) {
        s->mode = SC_TRIG; s->trig_ch = trig_ch; s->trig_edge = edge; s->pre = pre; s->post = post; s->rearm = rearm;
        s->desc_due = 0;                         /* the descriptor goes out with the capture */
    }
    scope_cs_exit(sv);
    return rc;
}

int scope_arm_i32(scope_t *s, uint16_t decim, uint16_t trig_ch, int32_t level, uint16_t edge, uint16_t pre, uint16_t post, uint16_t rearm)
{
    int rc = arm_common(s, decim, trig_ch, edge, pre, post, rearm);
    if (rc == 0) { s->trig_level_i = level; s->state = SCOPE_ARMED; }
    return rc;
}

int scope_arm_f32(scope_t *s, uint16_t decim, uint16_t trig_ch, float level, uint16_t edge, uint16_t pre, uint16_t post, uint16_t rearm)
{
    int rc = arm_common(s, decim, trig_ch, edge, pre, post, rearm);
    if (rc == 0) { s->trig_level_f = level; s->state = SCOPE_ARMED; }
    return rc;
}

void scope_stop(scope_t *s)
{
    uint16_t sv = scope_cs_enter();
    if (s->mode == SC_FREE && s->state == SCOPE_RUN) { s->flush = 1; }
    if (s->mode == SC_TRIG && (s->state == SCOPE_ARMED || s->state == SCOPE_POST)) s->state = SCOPE_IDLE;
    if (s->mode == SC_FREE) s->state = SCOPE_IDLE;
    scope_cs_exit(sv);
}

/* ---------- interrupt side ---------- */

typedef union { float f; uint32_t u; } f32u;

/* returns 1 when the channel crossed the trigger level since the previous stored sample; always updates the previous value */
static uint16_t crossed(scope_t *s)
{
    const scope_chan_t *c = &s->ch[s->trig_ch];
    const volatile uint16_t *p = c->ptr;
    uint16_t hit = 0;
    if (c->type == SCOPE_T_F32) {
        f32u u; float v, pv = s->prev_f, lv = s->trig_level_f;
        u.u = (uint32_t)p[0] | ((uint32_t)p[1] << 16);
        v = u.f;
        if (s->have_prev) {
            if (s->trig_edge == SCOPE_EDGE_RISING) hit = (uint16_t)((pv < lv) && (v >= lv));
            else                                   hit = (uint16_t)((pv > lv) && (v <= lv));
        }
        s->prev_f = v;
    } else if (c->type == SCOPE_T_U32) {
        uint32_t v = (uint32_t)p[0] | ((uint32_t)p[1] << 16), pv = (uint32_t)s->prev_i, lv = (uint32_t)s->trig_level_i;
        if (s->have_prev) {
            if (s->trig_edge == SCOPE_EDGE_RISING) hit = (uint16_t)((pv < lv) && (v >= lv));
            else                                   hit = (uint16_t)((pv > lv) && (v <= lv));
        }
        s->prev_i = (int32_t)v;
    } else {
        int32_t v, pv = s->prev_i, lv = s->trig_level_i;
        if (c->type == SCOPE_T_U16)      v = (int32_t)p[0];
        else if (c->type == SCOPE_T_S16) v = (int32_t)(int16_t)p[0];
        else                             v = (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 16));
        if (s->have_prev) {
            if (s->trig_edge == SCOPE_EDGE_RISING) hit = (uint16_t)((pv < lv) && (v >= lv));
            else                                   hit = (uint16_t)((pv > lv) && (v <= lv));
        }
        s->prev_i = v;
    }
    s->have_prev = 1;
    return hit;
}

void scope_sample_work(scope_t *s)
{
    uint16_t st = s->state, w, nw, i, hit = 0;
    uint16_t *d;
    const volatile uint16_t * const *q;
    if (st == SCOPE_IDLE || st == SCOPE_DONE) return;
    s->skip = (uint16_t)(s->decim - 1u);
    w = s->w;
    nw = (uint16_t)(w + s->wps); if (nw >= s->cap) nw = 0;
    if (s->mode == SC_FREE) {
        if (nw == s->r) { s->drops++; return; }          /* ring full: one sample lost, counted */
    } else if (st == SCOPE_ARMED) {
        hit = crossed(s);
        if (s->filled < s->pre) hit = 0;                 /* fewer than pre samples held since arming: not ready to trigger yet */
    }
    d = s->ring + w; q = s->wp;
    for (i = s->wps; i != 0u; i--) *d++ = **q++;
    s->w = nw;
    if (s->mode == SC_TRIG) {
        if (s->filled < s->cap_samples) s->filled++;
        if (st == SCOPE_POST) {
            if (--s->post_left == 0u) s->state = SCOPE_DONE;
        } else if (hit) {
            if (s->post == 0u) s->state = SCOPE_DONE; else { s->post_left = s->post; s->state = SCOPE_POST; }
        }
    }
}

/* ---------- main-loop side ---------- */

uint16_t scope_pending(const scope_t *s)
{
    uint16_t w = s->w, r = s->r;
    uint16_t words = (w >= r) ? (uint16_t)(w - r) : (uint16_t)(w + s->cap - r);
    return (uint16_t)(s->wps ? words / s->wps : 0u);
}

static void stage_done(scope_t *s, uint16_t n)
{
    s->tx_n = n; s->tx_i = 0;
    s->seq++; s->frames_sent++; s->frames_since_desc++;
}

static void build_desc(scope_t *s)
{
    uint16_t n = put_header(s->tx, s->seq, s->nch, 0, s->wps, SCOPE_F_DESC, 0, s->drops), i;
    for (i = 0; i < s->nch; i++) put_byte(s->tx, &n, s->ch[i].type);
    put_byte(s->tx, &n, s->mode);
    put_word(s->tx, &n, s->decim);
    put_word(s->tx, &n, s->trig_idx);
    n = put_crc(s->tx, n);
    stage_done(s, n);
    s->frames_since_desc = 0;
    s->desc_due = 0;
}

/* data frame of ns samples from the ring read position */
static void build_data(scope_t *s, uint16_t ns, uint16_t flags)
{
    uint16_t n = put_header(s->tx, s->seq, s->nch, ns, s->wps, flags, s->tx_idx, s->drops);
    uint16_t r = s->r, cnt = (uint16_t)(ns * s->wps);
    while (cnt--) {
        put_word(s->tx, &n, s->ring[r]);
        if (++r >= s->cap) r = 0;
    }
    n = put_crc(s->tx, n);
    s->r = r;
    s->tx_idx += ns;
    stage_done(s, n);
}

uint16_t scope_send_user(scope_t *s, const uint16_t *words, uint16_t nwords)
{
    uint16_t i;
    if (s->user_n != 0u || nwords == 0u || nwords > SCOPE_USER_MAX) return 0;
    if ((uint16_t)(SCOPE_HDR_BYTES + SCOPE_CRC_BYTES + 2u * nwords) > s->txcap) return 0;
    for (i = 0; i < nwords; i++) s->user[i] = words[i];
    s->user_n = nwords;                      /* written last: the main loop is the only reader */
    return 1;
}

static void push(scope_t *s)
{
    uint16_t took = scope_uart_write(s->tx + s->tx_i, (uint16_t)(s->tx_n - s->tx_i));
    s->tx_i = (uint16_t)(s->tx_i + took);
}

uint16_t scope_drain(scope_t *s)
{
    uint16_t st, avail, need;
    if (s->tx_i < s->tx_n) { push(s); if (s->tx_i < s->tx_n) return 1; }
    if (s->user_n != 0u) {                                   /* a user frame goes out ahead of the next data frame */
        uint16_t n = scope_pack_frame(s->tx, s->seq, s->nch, s->user_n, s->wps, SCOPE_F_USER, 0, s->drops, s->user, s->user_n);
        s->user_n = 0; stage_done(s, n); push(s);
        return 1;
    }
    if (s->wps == 0u) return 0;
    st = s->state;
    if (s->mode == SC_TRIG) {
        if (st == SCOPE_DONE && !s->last_pending) {          /* a capture just finished: fix the window, then send it */
            uint16_t total = (uint16_t)(s->pre + 1u + s->post), back;
            if (s->filled < total) total = s->filled;
            back = (uint16_t)(total * s->wps);
            s->r = (s->w >= back) ? (uint16_t)(s->w - back) : (uint16_t)(s->w + s->cap - back);
            s->remain = total; s->trig_idx = (uint16_t)(total - 1u - s->post); s->tx_idx = 0;
            s->last_pending = 1; s->desc_due = 1;
        }
        if (s->last_pending) {
            if (s->tx_i >= s->tx_n) {
                if (s->desc_due) build_desc(s);
                else if (s->remain) {
                    uint16_t ns = (s->remain < s->fr_samples) ? s->remain : s->fr_samples;
                    s->remain = (uint16_t)(s->remain - ns);
                    build_data(s, ns, (uint16_t)(SCOPE_F_TRIG | (s->remain == 0u ? SCOPE_F_LAST : 0u)));
                    if (s->remain == 0u) {
                        uint16_t sv = scope_cs_enter();
                        s->last_pending = 0;
                        if (s->rearm) {                      /* arm again; the interrupt was idle since the state went DONE */
                            s->w = 0; s->filled = 0; s->have_prev = 0; s->skip = 0;
                            s->state = SCOPE_ARMED;
                        } else s->state = SCOPE_IDLE;
                        scope_cs_exit(sv);
                    }
                }
                push(s);
            }
            return 1;
        }
        return 0;
    }
    /* free run */
    {
        uint16_t w = s->w, r = s->r;
        avail = (w >= r) ? (uint16_t)(w - r) : (uint16_t)(w + s->cap - r);
    }
    need = (uint16_t)(s->fr_samples * s->wps);
    if (s->desc_due || (s->state == SCOPE_RUN && s->frames_since_desc >= SC_DESC_EVERY)) {
        if (s->state == SCOPE_RUN || avail) { build_desc(s); push(s); return 1; }
    }
    if (avail >= need) { build_data(s, s->fr_samples, 0); push(s); return 1; }
    if (s->flush && avail) { build_data(s, (uint16_t)(avail / s->wps), 0); push(s); return 1; }
    if (s->flush && avail == 0u) s->flush = 0;
    return (uint16_t)(s->state == SCOPE_RUN);
}

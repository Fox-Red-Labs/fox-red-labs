#include <string.h>
#include "dd_store.h"
uint32_t dd_crc32(const void *p, uint32_t n) { const uint8_t *b = p; uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *b++; for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); } return ~c; }

/* Record word (w0, w1), both kinds:
 *   P: w0 = height_x10 | setting << 16 (bit 31 = 0);               w1 low 16 = 0
 *   E: w0 = event_id(15) | latched << 15 | drop_count(15) << 16 | 1 << 31;  w1 low 16 = checkin_ctr(15)
 *   w1 high 16 = CRC16 (low half of CRC32 over w0 and w1 low 16).  Bit 15 of w1 is always 0 so a record is never all ones. */
static uint16_t crc16(uint32_t w0, uint32_t w1) { uint32_t t[2] = { w0, w1 & 0xFFFFu }; return (uint16_t)dd_crc32(t, 8); }
static void enc_p(const dd_params_t *p, uint32_t w[2]) { w[0] = (uint32_t)p->height_x10 | ((uint32_t)p->setting_ver << 16); w[1] = (uint32_t)crc16(w[0], 0) << 16; }
static void enc_e(const dd_saved_t *s, uint32_t w[2]) {
    w[0] = (uint32_t)(s->event_id & 0x7FFFu) | ((uint32_t)(s->latched ? 1u : 0u) << 15) | ((uint32_t)(s->drop_count & 0x7FFFu) << 16) | 0x80000000u;
    uint32_t lo = s->checkin_ctr & 0x7FFFu; w[1] = lo | ((uint32_t)crc16(w[0], lo) << 16); }
static int rec_ok(const uint32_t w[2]) { return (w[1] & 0x8000u) == 0 && (uint16_t)(w[1] >> 16) == crc16(w[0], w[1]); }
static int blank(const uint32_t w[2]) { return w[0] == 0xFFFFFFFFu && w[1] == 0xFFFFFFFFu; }

typedef struct { int valid, blank, next, has_p, has_e; uint32_t gen; dd_saved_t s; } sec_t;   /* next: first free record word, DD_SECTOR_WORDS = full */
static void scan(const dd_flash_t *f, unsigned sec, sec_t *o) {
    memset(o, 0, sizeof *o); o->blank = 1; uint32_t w[2]; int last = 0;
    f->read(sec * DD_SECTOR_BYTES, w, 8);
    o->valid = w[0] == (dd_crc32(&w[1], 4) ^ DD_HDR_MAGIC) && !blank(w); o->gen = w[1];
    if (!blank(w)) o->blank = 0;
    for (unsigned i = 1; i < DD_SECTOR_WORDS; i++) {
        f->read(sec * DD_SECTOR_BYTES + i * 8u, w, 8);
        if (blank(w)) continue;
        o->blank = 0; last = (int)i;
        if (!o->valid || !rec_ok(w)) continue;
        if (w[0] & 0x80000000u) { o->has_e = 1; o->s.event_id = (uint16_t)(w[0] & 0x7FFFu); o->s.latched = (uint8_t)((w[0] >> 15) & 1u);
            o->s.drop_count = (uint16_t)((w[0] >> 16) & 0x7FFFu); o->s.checkin_ctr = (uint16_t)(w[1] & 0x7FFFu); }
        else { o->has_p = 1; o->s.p.height_x10 = (uint16_t)(w[0] & 0xFFFFu); o->s.p.setting_ver = (uint8_t)(w[0] >> 16); }
    }
    o->next = last + 1;
}
/* active sector: the valid one with the higher generation (wrap-safe). -1 if none. */
static int pick(const sec_t s[2]) {
    if (s[0].valid && s[1].valid) return (int32_t)(s[1].gen - s[0].gen) > 0 ? 1 : 0;
    return s[0].valid ? 0 : s[1].valid ? 1 : -1;
}
static void scan2(const dd_flash_t *f, sec_t s[2]) { scan(f, 0, &s[0]); scan(f, 1, &s[1]); }

int dd_store_load(const dd_flash_t *f, dd_saved_t *out) {
    sec_t s[2]; scan2(f, s); int a = pick(s);
    if (a < 0 || (!s[a].has_p && !s[a].has_e)) return 0;
    if (s[a].has_p) out->p = s[a].s.p;
    if (s[a].has_e) { out->event_id = s[a].s.event_id; out->drop_count = s[a].s.drop_count; out->checkin_ctr = s[a].s.checkin_ctr; out->latched = s[a].s.latched; }
    return 1;
}
static int put(const dd_flash_t *f, unsigned sec, unsigned word, const uint32_t w[2]) { return f->program64(sec * DD_SECTOR_BYTES + word * 8u, w) ? DD_ST_PROGRAM : 0; }
static int append(const dd_flash_t *f, const dd_params_t *p, const dd_saved_t *e) {   /* exactly one of p, e */
    sec_t s[2]; scan2(f, s); int a = pick(s); uint32_t w[2];
    if (a < 0) return DD_ST_NOT_READY;
    if (p) enc_p(p, w); else enc_e(e, w);
    if (s[a].next < (int)DD_SECTOR_WORDS) return put(f, (unsigned)a, (unsigned)s[a].next, w);
    /* rollover, word writes only: carried records into the erased spare, header last */
    unsigned sp = (unsigned)(1 - a);
    if (!s[sp].blank) return DD_ST_NO_SPARE;
    dd_saved_t m = s[a].s; if (p) m.p = *p; else { m.event_id = e->event_id; m.drop_count = e->drop_count; m.checkin_ctr = e->checkin_ctr; m.latched = e->latched; }
    unsigned n = 1; int r;
    if (s[a].has_p || p) { enc_p(&m.p, w); if ((r = put(f, sp, n++, w))) return r; }
    if (s[a].has_e || e) { enc_e(&m, w); if ((r = put(f, sp, n++, w))) return r; }
    uint32_t gen = s[a].gen + 1u; w[1] = gen; w[0] = dd_crc32(&gen, 4) ^ DD_HDR_MAGIC;
    return put(f, sp, 0, w);
}
int dd_store_save_params(const dd_flash_t *f, const dd_params_t *p) { return append(f, p, 0); }
int dd_store_save_event(const dd_flash_t *f, const dd_saved_t *e) { return append(f, 0, e); }

static int erase_checked(const dd_flash_t *f, unsigned sec) {
    for (unsigned a = 0; a < DD_FLASH_ERASE_ATTEMPTS; a++) {
        uint16_t mv = f->batt_mv();      /* an invalid or out-of-range reading fails closed like a weak cell: no erase, try at the next check-in */
        if (mv == DD_VINB_INVALID_MV || mv > DD_VINB_MAX_VALID_MV || mv < DD_VINB_MIN_FOR_ERASE_MV) return 1;
        if (f->erase(sec) == 0) return 0;
    }
    return DD_ST_PROGRAM;
}
int dd_store_maintain(const dd_flash_t *f) {
    sec_t s[2]; scan2(f, s); int a = pick(s); int r;
    if (a < 0) {                                  /* blank or damaged chip: format sector 0 */
        if (!s[0].blank) { if ((r = erase_checked(f, 0))) return r; }
        uint32_t gen = 1, w[2] = { dd_crc32(&gen, 4) ^ DD_HDR_MAGIC, gen };
        if ((r = put(f, 0, 0, w))) return r;
        scan2(f, s); a = 0;
    }
    unsigned sp = (unsigned)(1 - a);
    if (!s[sp].blank) return erase_checked(f, sp);      /* retired or half-written spare */
    return 0;
}
int dd_persist(const dd_flash_t *f, dd_ctx_t *c) {
    dd_saved_t s; int r;
    if (!dd_take_saved(c, &s)) return 0;
    r = dd_store_save_event(f, &s);
    if (r < 0) c->persist_needed = 1;
    return r;
}

/* 1 = the record is stored (or nothing to store), 0 = held, 2 = held too long: print anyway with the flag. */
static int persist_service(const dd_flash_t *f, dd_ctx_t *c, dd_hold_t *h, uint32_t now, int force) {
    if (!c->persist_needed) { h->holding = 0; return 1; }
    if (!h->holding || force || (int32_t)(now - h->next_try) >= 0) {   /* a held write is retried at DD_PERSIST_RETRY_MS, not every loop pass */
        if (dd_persist(f, c) >= 0) { h->holding = 0; return 1; }
        if (!h->holding) { h->holding = 1; h->since = now; }
        h->next_try = now + DD_PERSIST_RETRY_MS;
        dd_store_maintain(f);                                    /* erase a retired sector if the cell allows, then rewrite */
        if (dd_persist(f, c) >= 0) { h->holding = 0; return 1; }
    }
    return (now - h->since >= DD_PERSIST_GIVEUP_MS) ? 2 : 0;
}
int dd_next_event(const dd_flash_t *f, dd_ctx_t *c, dd_hold_t *h, uint32_t now, dd_event_t *e) {
    int r = persist_service(f, c, h, now, 0);
    if (!r || !dd_events_waiting(c)) return 0;
    dd_take_event(c, e);
    if (r == 2) { e->flags |= DD_FLAG_NOT_PERSISTED; return 2; }
    return 1;
}
int dd_checkin_service(const dd_flash_t *f, dd_ctx_t *c, dd_hold_t *h, uint32_t now, int *maint) {
    *maint = 0;
    if (persist_service(f, c, h, now, 1) == 0) return -1;      /* still held: the caller answers ERR BUSY */
    if (dd_checkin(c) < 0) return -1;
    *maint = dd_store_maintain(f);
    return 0;
}
int dd_store_free_words(const dd_flash_t *f) { sec_t s[2]; scan2(f, s); int a = pick(s); return a < 0 ? -1 : (int)DD_SECTOR_WORDS - s[a].next; }

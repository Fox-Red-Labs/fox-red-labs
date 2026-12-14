#include <string.h>
#include "dd_core.h"

static uint32_t isqrt32(uint32_t v) { uint32_t r = 0, b = 1u << 30; while (b > v) b >>= 2;
    while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }

/* t = sqrt(2 h / g); h in mm = x10 * 2.54, so t_ms^2 = 2 * h_mm * 1e6 / g_mm_s2 */
uint32_t dd_fall_time_ms(uint16_t h) {
    uint64_t hmm_x100 = (uint64_t)h * 254u;                      /* h_mm * 100 */
    uint64_t t2 = (2u * hmm_x100 * 1000000ull) / (100ull * DD_G_MM_S2);  /* ms^2 */
    return isqrt32((uint32_t)t2);
}
uint32_t dd_min_freefall_ms(uint16_t h) { return dd_fall_time_ms(h) * DD_FF_MIN_PCT / 100u; }

void dd_init(dd_ctx_t *c, const dd_params_t *p) {
    memset(c, 0, sizeof *c);
    c->p = *p;
    if (c->p.height_x10 < DD_HEIGHT_MIN_X10 || c->p.height_x10 > DD_HEIGHT_MAX_X10) c->p.height_x10 = DD_HEIGHT_DEFAULT_X10;
    c->batt_mv = 3000;
}

void dd_restore(dd_ctx_t *c, const dd_saved_t *s, int power_loss) {
    c->persist_needed = 1;                      /* a fresh chip stores its seed too: check-ins 1 to 7 must not restart at 1 after a reset */
    if (!s) return;
    if (s->p.height_x10 >= DD_HEIGHT_MIN_X10 && s->p.height_x10 <= DD_HEIGHT_MAX_X10) c->p = s->p;
    c->event_id = s->event_id & 0x7FFF; c->drop_count = s->drop_count & 0x7FFF;
    c->checkin_ctr = (uint16_t)((s->checkin_ctr + DD_CHECKIN_PERSIST_EVERY) & 0x7FFF);
    c->led_latched = (power_loss && s->latched) ? 1 : 0;
    c->persist_needed = 1;                      /* store the new check-in seed and any cleared latch now, so the next reset cannot reuse them */
}
int dd_take_saved(dd_ctx_t *c, dd_saved_t *s) {
    if (!c->persist_needed) return 0;
    c->persist_needed = 0;
    s->p = c->p; s->event_id = c->event_id; s->drop_count = c->drop_count; s->checkin_ctr = c->checkin_ctr; s->latched = (uint8_t)(c->led_latched ? 1 : 0);
    return 1;
}

static uint8_t batt_code(uint16_t mv) { int v = ((int)mv - 2000 + 10) / 20; return (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v); }

static void make_event(dd_ctx_t *c, dd_event_t *e, uint32_t ff_ms, uint16_t peak, uint8_t cls) {
    memset(e, 0, sizeof *e);
    c->event_id = (c->event_id + 1) & 0x7FFF;
    if (cls == DD_CLASS_DROP) c->drop_count = (c->drop_count + 1) & 0x7FFF;
    e->event_id = c->event_id; e->drop_count = c->drop_count;
    e->freefall_ms = (uint16_t)(ff_ms > 32767 ? 32767 : ff_ms);
    e->peak_g = peak > 400 ? 400 : peak;
    e->flags = (uint8_t)((peak >= DD_PEAK_G_SATURATED ? 1u : 0u) | (c->batt_mv < DD_LOW_BATT_MV ? 2u : 0u) | (cls << 4));
    e->confidence = cls == DD_CLASS_DROP ? 100 : cls == DD_CLASS_HIT ? 60 : 0;   /* rule-based baseline: no model yet */
    c->persist_needed = 1;                      /* id (and drop count) moved */
    e->batt_code = batt_code(c->batt_mv); e->setting_ver = c->p.setting_ver; e->checkin_ctr = c->checkin_ctr;
}

static void qpush(dd_ctx_t *c, const dd_event_t *e) {      /* never overwrites: a full FIFO counts the loss */
    if (c->q_n >= DD_OUTQ_DEPTH) { c->lost_events++; return; }
    c->q[(c->q_head + c->q_n) % DD_OUTQ_DEPTH] = *e; c->q_n++;
}
static void deliver(dd_ctx_t *c, const dd_event_t *e, uint32_t t_ms) {
    if (c->state == DD_REPORT) {              /* second event inside the report window: hold it */
        if (!c->have_pending) { c->pending = *e; c->have_pending = 1; } else c->lost_events++;
        return;
    }
    qpush(c, e);
    c->state = DD_REPORT; c->report_start_ms = t_ms;
    if (((e->flags >> 4) & 3u) == DD_CLASS_DROP) { c->led_latched = 1; c->persist_needed = 1; }
}

void dd_on_freefall(dd_ctx_t *c, uint32_t t_ms) {
    if (c->state == DD_STANDBY) { c->state = DD_ARMED; c->ff_start_ms = t_ms; }
    else if (c->state == DD_REPORT) { c->rep_armed = 1; c->rep_ff_start_ms = t_ms; }   /* a second drop during the report: keep its free fall */
    else c->stat_ignored_arms++;
}

void dd_on_impact(dd_ctx_t *c, uint32_t t_ms, uint16_t peak_g) {
    dd_event_t e; uint32_t ff = 0; uint8_t cls = DD_CLASS_HIT;
    if (c->state == DD_ARMED) {
        ff = t_ms - c->ff_start_ms;
        if (ff >= dd_min_freefall_ms(c->p.height_x10)) cls = DD_CLASS_DROP;   /* a 2 cm set-down is ~64 ms: below the gate */
        c->state = DD_STANDBY;
    } else if (c->state == DD_REPORT && c->rep_armed) {
        ff = t_ms - c->rep_ff_start_ms; c->rep_armed = 0;
        if (ff >= dd_min_freefall_ms(c->p.height_x10)) cls = DD_CLASS_DROP;
    }
    make_event(c, &e, ff, peak_g, cls);
    deliver(c, &e, t_ms);
}

void dd_poll(dd_ctx_t *c, uint32_t t_ms) {
    if (c->state == DD_ARMED && t_ms - c->ff_start_ms > DD_FF_WAIT_TIMEOUT_MS) c->state = DD_STANDBY;   /* stuck or missing interrupt */
    if (c->rep_armed && t_ms - c->rep_ff_start_ms > DD_FF_WAIT_TIMEOUT_MS) c->rep_armed = 0;   /* free fall in the window, impact never came */
    if (c->state == DD_REPORT && t_ms - c->report_start_ms >= DD_REPORT_WINDOW_MS) {
        c->state = DD_STANDBY;
        if (c->have_pending) { qpush(c, &c->pending); c->have_pending = 0; c->state = DD_REPORT; c->report_start_ms = t_ms;
            if (((c->pending.flags >> 4) & 3u) == DD_CLASS_DROP) { c->led_latched = 1; c->persist_needed = 1; } }
        else if (c->rep_armed) { c->state = DD_ARMED; c->ff_start_ms = c->rep_ff_start_ms; c->rep_armed = 0; }   /* the window ended mid fall: that fall is now the armed one */
    }
}

int dd_checkin(dd_ctx_t *c) {
    int pn = c->persist_needed;
    if (c->q_n >= DD_OUTQ_DEPTH) return -1;
    dd_event_t e; c->checkin_ctr = (c->checkin_ctr + 1) & 0x7FFF;
    make_event(c, &e, 0, 0, DD_CLASS_NONE);
    c->event_id = (c->event_id - 1) & 0x7FFF; e.event_id = c->event_id;   /* a check-in does not consume an event id */
    e.flags |= 8u; e.confidence = 0; e.checkin_ctr = c->checkin_ctr;
    c->persist_needed = pn || (c->checkin_ctr % DD_CHECKIN_PERSIST_EVERY) == 0;   /* every Nth check-in only (flash wear, radio-time energy) */
    qpush(c, &e);
    return 0;
}
void dd_set_batt_mv(dd_ctx_t *c, uint16_t mv) { c->batt_mv = mv; }
int dd_events_waiting(const dd_ctx_t *c) { return c->q_n; }
int dd_take_event(dd_ctx_t *c, dd_event_t *e) { if (!c->q_n) return 0; *e = c->q[c->q_head]; c->q_head = (uint8_t)((c->q_head + 1u) % DD_OUTQ_DEPTH); c->q_n--; return 1; }

/* ---- $FD line (system/fielddata/fd.py make_line): "$FD,n=<n>,app=3,1=..,..,9=..*HH\n", XOR of the bytes between $ and * ---- */
static size_t put_u(char *b, size_t i, size_t cap, uint32_t v) { char t[11]; int n = 0; do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n && i < cap) b[i++] = t[--n]; return i; }
static size_t put_s(char *b, size_t i, size_t cap, const char *s) { while (*s && i < cap) b[i++] = *s++; return i; }
size_t dd_format_fd(const dd_event_t *e, uint16_t n, char *b, size_t cap) {
    size_t i = 0; if (cap < 120) return 0;
    b[i++] = '$'; size_t s = i;
    i = put_s(b, i, cap, "FD,n="); i = put_u(b, i, cap, n); i = put_s(b, i, cap, ",app="); i = put_u(b, i, cap, DD_APP_ID);
    uint16_t v[9] = { e->event_id, e->drop_count, e->freefall_ms, e->peak_g, e->flags, e->confidence, e->batt_code,
                      (uint16_t)(((DD_FW_VERSION & 127u) << 8) | e->setting_ver), e->checkin_ctr };
    for (unsigned k = 0; k < 9; k++) { b[i++] = ','; i = put_u(b, i, cap, k + 1); b[i++] = '='; i = put_u(b, i, cap, v[k]); }
    uint8_t x = 0; for (size_t k = s; k < i; k++) x ^= (uint8_t)b[k];
    b[i++] = '*'; b[i++] = "0123456789ABCDEF"[x >> 4]; b[i++] = "0123456789ABCDEF"[x & 15]; b[i++] = '\n'; b[i] = 0;
    return i;
}

/* ---- commands: GET HEIGHT | SET HEIGHT <inches or tenths> | GET ALL ; reply "OK ..." or "ERR ..." ---- */
static int parse_x10(const char *s, uint16_t *out) {          /* "10", "10.5", "105" is NOT accepted as tenths: inches only */
    uint32_t w = 0, f = 0; int seen = 0;
    while (*s >= '0' && *s <= '9') { w = w * 10 + (uint32_t)(*s++ - '0'); seen = 1; if (w > 1000) return 0; }
    if (*s == '.') { s++; if (*s >= '0' && *s <= '9') { f = (uint32_t)(*s++ - '0'); } else return 0; }
    if (*s || !seen) return 0;
    *out = (uint16_t)(w * 10 + f); return 1;
}
int dd_command(dd_ctx_t *c, const char *line, char *out, size_t cap) {
    char tmp[40]; size_t i = 0;
    if (cap < 48) return 0;
    if (strncmp(line, "GET HEIGHT", 10) == 0 && !line[10]) {
        i = put_s(out, 0, cap, "OK HEIGHT_IN "); i = put_u(out, i, cap, c->p.height_x10 / 10u); out[i++] = '.'; i = put_u(out, i, cap, c->p.height_x10 % 10u);
        i = put_s(out, i, cap, " SETTING "); i = put_u(out, i, cap, c->p.setting_ver); i = put_s(out, i, cap, " MIN_FF_MS ");
        i = put_u(out, i, cap, dd_min_freefall_ms(c->p.height_x10)); out[i++] = '\n'; out[i] = 0; return 0;
    }
    if (strncmp(line, "SET HEIGHT ", 11) == 0) {
        uint16_t h;
        strncpy(tmp, line + 11, sizeof tmp - 1); tmp[sizeof tmp - 1] = 0;
        if (!parse_x10(tmp, &h) || h < DD_HEIGHT_MIN_X10 || h > DD_HEIGHT_MAX_X10) { i = put_s(out, 0, cap, "ERR HEIGHT 8.0 to 12.0 inches\n"); out[i] = 0; return 0; }
        c->p.height_x10 = h; c->p.setting_ver++; c->params_dirty = 1;
        i = put_s(out, 0, cap, "OK SET HEIGHT_IN "); i = put_u(out, i, cap, h / 10u); out[i++] = '.'; i = put_u(out, i, cap, h % 10u);
        i = put_s(out, i, cap, " SETTING "); i = put_u(out, i, cap, c->p.setting_ver); out[i++] = '\n'; out[i] = 0; return 1;
    }
    i = put_s(out, 0, cap, "ERR UNKNOWN\n"); out[i] = 0; return 0;
}

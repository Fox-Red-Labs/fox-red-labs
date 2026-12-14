#include "dd_capture.h"
#include <string.h>
uint16_t ddc_crc16(const uint8_t *p, size_t n) { uint16_t c = 0xFFFF; while (n--) { c ^= (uint16_t)(*p++) << 8; for (int i = 0; i < 8; i++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1); } return c; }
size_t ddc_frame(uint8_t *o, uint8_t type, const uint8_t *pl, uint16_t n) {
    o[0] = 0xA5; o[1] = 0x5A; o[2] = type; o[3] = (uint8_t)n; o[4] = (uint8_t)(n >> 8); memcpy(o + 5, pl, n);
    uint16_t c = ddc_crc16(o + 2, (size_t)n + 3u); o[5 + n] = (uint8_t)c; o[6 + n] = (uint8_t)(c >> 8); return (size_t)n + 7u;
}
int ddc_parse_cap(const char *s, int *kind, uint32_t *h, uint32_t *rec) {
    uint32_t v[3]; int i;
    if (s[0] != 'C' || s[1] != 'A' || s[2] != 'P' || s[3] != ' ') return 0;
    s += 4;
    for (i = 0; i < 3; i++) {
        uint32_t x = 0; int d = 0;
        while (*s == ' ') s++;
        while (*s >= '0' && *s <= '9') { if (++d > 9) return 0; x = x * 10u + (uint32_t)(*s++ - '0'); }
        if (!d) return 0;
        v[i] = x;
    }
    while (*s == ' ') s++;
    if (*s) return 0;
    *kind = (int)v[0]; *h = v[1]; *rec = v[2]; return 1;
}
static uint32_t rnd(ddc_sim_t *s) { s->rng = s->rng * 1664525u + 1013904223u; return s->rng >> 8; }
static int noise(ddc_sim_t *s, int amp_mg) { return amp_mg ? (int)(rnd(s) % (uint32_t)(2 * amp_mg + 1)) - amp_mg : 0; }
/* Free fall time for a height in tenths of an inch: t = sqrt(2h/g), h = in10 x 2.54 mm, as integer microseconds (sqrt by Newton). */
static uint32_t ff_us_for(uint32_t in10) {
    if (in10 == 0 || in10 > DDC_MAX_IN10) return 0;                 /* callers validate; never divide by zero */
    uint64_t h_um = (uint64_t)in10 * 2540u;                      /* 0.1 in = 2.54 mm = 2540 um */
    uint64_t t2 = h_um * 200000000ull / 981ull;   /* 2 h / g in us^2: h_um x 2e6 / 9.81 */                    /* t^2 in us^2 x 1e0: 2h/g with h in um -> (2*h_um/9.81e6 m/s^2... scaled) */
    uint64_t x = 300000u; for (int i = 0; i < 40; i++) x = (x + t2 / x) / 2u;   /* t2 = 2 h_um / 9.81 x 1e6 -> us^2 */
    return (uint32_t)x;
}
static const uint32_t PRE_US = 300000u, POST_US = 600000u;
void ddc_sim_start(ddc_sim_t *s, int kind, uint32_t in10, uint32_t record) {
    s->rng = 12345u + record * 7919u + (uint32_t)kind * 104729u; s->kind = kind; s->height_in10 = in10; s->record = record;
    s->ff_us = kind == DDC_DROP ? ff_us_for(in10) : kind == DDC_SETDOWN ? ff_us_for(8u) : kind == DDC_TIPOVER ? 0u : 0u;   /* set-down: 2 cm class, 64 ms */
    s->hit_us = PRE_US + s->ff_us;
}
uint32_t ddc_window_ms(const ddc_sim_t *s) { return (s->hit_us + POST_US) / 1000u; }
/* Acceleration in mg for time t_us: gravity along z at rest; a drop is free fall then a half-sine pulse of 1 ms and a decaying ring. */
static void accel(ddc_sim_t *s, uint32_t t_us, int *x, int *y, int *z, int *sat_hint) {
    *x = *y = 0; *z = 1000; *sat_hint = 0;
    int a = s->kind;
    if (a == DDC_STILL) { *x = noise(s, 8); *y = noise(s, 8); *z = 1000 + noise(s, 8); return; }
    if (a == DDC_CARRY) { int ph = (int)((t_us / 1000u) % 500u); int sw = ph < 250 ? ph : 500 - ph; *x = (sw - 125) * 4; *y = noise(s, 30); *z = 1000 + (sw - 125) * 3 + noise(s, 30); return; }
    if (a == DDC_TIPOVER) {                                       /* slow rotation of the gravity vector, then a soft thud */
        uint32_t d = t_us > PRE_US ? t_us - PRE_US : 0; int k = d > 200000u ? 1000 : (int)(d / 200u);
        *x = k; *z = 1000 - k / 2; if (d > 200000u && d < 203000u) *z += 6000;      /* 6 g thud */
        *x += noise(s, 8); *z += noise(s, 8); return; }
    if (t_us < PRE_US) { *x = noise(s, 8); *y = noise(s, 8); *z = 1000 + noise(s, 8); return; }          /* drop and set-down */
    if (t_us < s->hit_us) { *x = noise(s, 15); *y = noise(s, 15); *z = 20 + noise(s, 15); return; }       /* free fall: about 0.02 g */
    uint32_t d = t_us - s->hit_us; int peak = s->kind == DDC_DROP ? 30000 + (int)s->height_in10 * 1500 : 13000;   /* mg: 30 g + 1.5 g per 0.1 in; set-down 9 g (assumed shapes) */
    int p = 0;
    if (d < 1000u) { int q = (int)(d * 2u); p = (int)(((int64_t)peak * (q < 1000 ? q : 2000 - q)) / 1000); }
    else if (d < 60000u) { int sgn = ((d / 700u) & 1u) ? -1 : 1; p = sgn * (int)(((int64_t)peak / 4) * (60000u - d) / 60000u); }
    *z = 1000 + p; *x = noise(s, 15) + p / 6; *y = noise(s, 15); *sat_hint = 0;
}
static int16_t q(int mg, int lsb_mg, int lim_mg, uint8_t *fl) {
    int v = mg; if (v > lim_mg) { v = lim_mg; *fl |= 1; } if (v < -lim_mg) { v = -lim_mg; *fl |= 1; }
    return (int16_t)(v / lsb_mg);
}
ddc_s3 ddc_sim_371(ddc_sim_t *s, uint32_t i, uint8_t *fl) {
    int x, y, z, h; uint32_t t = (uint32_t)(((uint64_t)i * 1000000u) / DDC_ODR371); accel(s, t, &x, &y, &z, &h);
    ddc_s3 r = { q(x, DDC_MG371, 200000, fl), q(y, DDC_MG371, 200000, fl), q(z, DDC_MG371, 200000, fl) }; return r;
}
ddc_s3 ddc_sim_366(ddc_sim_t *s, uint32_t i, uint8_t *fl) {
    int x, y, z, h; uint32_t t = i * (1000000u / DDC_ODR366); accel(s, t, &x, &y, &z, &h);
    ddc_s3 r = { q(x, DDC_MG366, 8000, fl), q(y, DDC_MG366, 8000, fl), q(z, DDC_MG366, 8000, fl) }; return r;
}
static void w16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void w32(uint8_t *p, uint32_t v) { w16(p, v); w16(p + 2, v >> 16); }
#define CH371 40u
#define CH366 25u
size_t ddc_record(int kind, uint32_t in10, uint32_t rec, uint32_t trig, ddc_put_t put, void *ctx) {
    if (kind < 0 || kind >= DDC_KINDS || in10 > DDC_MAX_IN10 || (kind == DDC_DROP && in10 == 0) || trig > 65535u) return 0;   /* 0 = refused, nothing sent */
    ddc_sim_t s; ddc_sim_start(&s, kind, in10, rec); uint8_t pl[16 + CH371 * 6], fr[16 + CH371 * 6 + 8]; size_t tot = 0, n;
    uint32_t n371 = (uint32_t)(((uint64_t)ddc_window_ms(&s) * DDC_ODR371) / 1000u), n366 = ddc_window_ms(&s) * DDC_ODR366 / 1000u;
    pl[0] = 1; w32(pl + 1, rec); pl[5] = (uint8_t)kind; w16(pl + 6, in10); w16(pl + 8, DDC_ODR371); w16(pl + 10, DDC_ODR366); w16(pl + 12, 200); w16(pl + 14, 8);
    { uint8_t h2[32]; memcpy(h2, pl, 16); w16(h2 + 16, DDC_MG371); w16(h2 + 18, DDC_MG366); w16(h2 + 20, trig); w32(h2 + 22, 0x5CA10005u);
      n = ddc_frame(fr, 1, h2, 26); put(fr, n, ctx); tot += n; }
    uint32_t i371 = 0, i366 = 0, q371 = 0, q366 = 0; int16_t maxz = 0; int ffs = 0; uint32_t ff_start = 0, ff_len = 0;
    while (i371 < n371 || i366 < n366) {
        int do371 = i371 < n371 && (i366 >= n366 || (uint64_t)i371 * DDC_ODR366 <= (uint64_t)i366 * DDC_ODR371);
        uint8_t fl = 0, cnt = 0; uint8_t *p = pl + 10;
        uint32_t lim = do371 ? n371 - i371 : n366 - i366, per = do371 ? CH371 : CH366; if (lim > per) lim = per;
        for (uint32_t k = 0; k < lim; k++) {
            ddc_s3 v = do371 ? ddc_sim_371(&s, i371 + k, &fl) : ddc_sim_366(&s, i366 + k, &fl);
            w16(p, (uint16_t)v.x); w16(p + 2, (uint16_t)v.y); w16(p + 4, (uint16_t)v.z); p += 6; cnt++;
            if (do371) { int16_t a = v.z < 0 ? -v.z : v.z; if (a > maxz) maxz = a; }
            else { int mg = ((int)v.x * v.x + (int)v.y * v.y + (int)v.z * v.z); int low = mg < 120 * 120; uint32_t tms = (i366 + k) * 10u;       /* |a| < 0.12 g */
                   if (low) { if (!ffs) { ffs = 1; ff_start = tms; } ff_len = tms - ff_start + 10u; } else ffs = 0; }
        }
        w32(pl, do371 ? q371++ : q366++); w32(pl + 4, do371 ? (uint32_t)(((uint64_t)i371 * 1000000u) / DDC_ODR371) : i366 * 10000u); pl[8] = cnt; pl[9] = fl;
        n = ddc_frame(fr, do371 ? 2 : 3, pl, (uint16_t)(10u + cnt * 6u)); put(fr, n, ctx); tot += n;
        if (do371) i371 += lim; else i366 += lim;
    }
    { uint8_t e[9]; uint32_t pk = (uint32_t)maxz * DDC_MG371 / 100u;         /* g x10 */
      uint8_t said = (kind == DDC_DROP && ff_len >= 150) ? 2 : (pk >= 100) ? 1 : 0;      /* the gate class: 150 ms of free fall plus a hit = drop, a hit alone = hit */
      w32(e, ddc_window_ms(&s)); e[4] = said; w16(e + 5, ff_len); w16(e + 7, (uint16_t)pk); n = ddc_frame(fr, 4, e, 9); put(fr, n, ctx); tot += n; }
    { uint8_t e[12]; w32(e, rec); w32(e + 4, n371); w32(e + 8, n366); n = ddc_frame(fr, 5, e, 12); put(fr, n, ctx); tot += n; }
    return tot;
}

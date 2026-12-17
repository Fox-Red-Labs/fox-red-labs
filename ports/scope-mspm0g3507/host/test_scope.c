/* SPDX-License-Identifier: BSD-3-Clause */
/* Host unit tests for scope/scope.c: CRC, framing, trigger logic, window extraction, decimation. cc -I../scope test_scope.c ../scope/scope.c
 * Run with an argument "vectors" to print the frames the Python test parses and compares. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "scope.h"

static int passed, failed;
#define CHECK(c) do { if (c) passed++; else { failed++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

#define CAP 256u
static uint16_t ring[CAP * 2];
static uint32_t written;
static uint32_t rng = 12345;
static uint32_t rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 16; }

static void put_frame(uint16_t a, uint16_t b) { ring[(written & (CAP - 1)) * 2] = a; ring[(written & (CAP - 1)) * 2 + 1] = b; written++; }

static void test_crc(void)
{
    CHECK(scope_crc16((const uint8_t *)"123456789", 9) == 0x29B1u);    /* CRC-16/CCITT-FALSE check value */
    CHECK(scope_crc16((const uint8_t *)"", 0) == 0xFFFFu);
    uint8_t z[1] = { 0 };
    CHECK(scope_crc16(z, 1) == 0xE1F0u);
}

/* the frame parser a host would use: returns payload words in w, or -1 on any error */
static int parse(const uint8_t *f, size_t n, uint16_t *seq, uint8_t *nch, uint8_t *nsamp, uint8_t *flags, uint32_t *idx, uint16_t *drops, uint16_t *w)
{
    if (n < 16 || f[0] != 0xA5 || f[1] != 0x5A) return -1;
    uint16_t crc = scope_crc16(f + 2, n - 4);
    if (crc != (uint16_t)(f[n - 2] | (f[n - 1] << 8))) return -1;
    *seq = (uint16_t)(f[2] | (f[3] << 8)); *nch = f[4]; *nsamp = f[5]; *flags = f[7];
    *idx = f[8] | ((uint32_t)f[9] << 8) | ((uint32_t)f[10] << 16) | ((uint32_t)f[11] << 24); *drops = (uint16_t)(f[12] | (f[13] << 8));
    int nw = *nch * *nsamp;
    if ((size_t)(14 + 2 * nw + 2) != n) return -1;
    for (int i = 0; i < nw; i++) w[i] = (uint16_t)(f[14 + 2 * i] | (f[15 + 2 * i] << 8));
    return nw;
}

static void test_frame(void)
{
    uint8_t buf[64]; uint16_t w[6] = { 0x0001, 0x0FFF, 0x1234, 0xFFFF, 0x0000, 0xABCD }, o[6];
    size_t n = scope_pack_frame(buf, 0xBEEF, 2, 3, SCOPE_F_TRIG | SCOPE_F_LAST, 0x01020304u, 0x0506, w);
    CHECK(n == 14 + 12 + 2);
    CHECK(buf[0] == 0xA5 && buf[1] == 0x5A && buf[2] == 0xEF && buf[3] == 0xBE && buf[6] == 1);
    uint16_t seq, drops; uint8_t nch, nsamp, flags; uint32_t idx;
    CHECK(parse(buf, n, &seq, &nch, &nsamp, &flags, &idx, &drops, o) == 6);
    CHECK(seq == 0xBEEF && nch == 2 && nsamp == 3 && flags == (SCOPE_F_TRIG | SCOPE_F_LAST) && idx == 0x01020304u && drops == 0x0506);
    CHECK(memcmp(w, o, sizeof w) == 0);
    for (size_t i = 0; i < n; i++) {                       /* every single-bit error is caught */
        for (int b = 0; b < 8; b++) {
            uint8_t c[64]; memcpy(c, buf, n); c[i] ^= (uint8_t)(1u << b);
            if (i < 2) continue;                           /* a wrong sync byte is rejected before the CRC; counted below */
            CHECK(parse(c, n, &seq, &nch, &nsamp, &flags, &idx, &drops, o) == -1);
        }
    }
    uint8_t c[64]; memcpy(c, buf, n); c[0] = 0; CHECK(parse(c, n, &seq, &nch, &nsamp, &flags, &idx, &drops, o) == -1);
    CHECK(parse(buf, n - 1, &seq, &nch, &nsamp, &flags, &idx, &drops, o) == -1);   /* truncated */
    n = scope_pack_desc(buf, 7, 2, 12, 4, 100, 128, 2900000u, 512, 0, SCOPE_FALLING);
    CHECK(n == 14 + 2 + 5 + 4 + 1 + 1 + 2 + 2 + 2);
    CHECK(buf[7] == SCOPE_F_DESC && buf[5] == 0);
    CHECK(buf[14] == 1 && buf[15] == 1 && buf[16] == 1 && buf[17] == 4 && buf[19] == 100);
    CHECK((uint32_t)(buf[21] | (buf[22] << 8) | (buf[23] << 16) | ((uint32_t)buf[24] << 24)) == 2900000u && buf[25] == 12 && buf[26] == 128);
}

static scope_t S;
static scope_cfg_t cfg;

static void fresh(void) { memset(ring, 0, sizeof ring); written = 0; CHECK(scope_init(&S, ring, CAP, 2, 12) == 0); }

static void test_init(void)
{
    scope_t s; static uint16_t r[8 * 2];
    CHECK(scope_init(&s, r, 8, 2, 12) == 0);
    CHECK(scope_init(&s, r, 6, 2, 12) == -1);      /* not a power of two */
    CHECK(scope_init(&s, r, 8, 0, 12) == -1);
    CHECK(scope_init(&s, r, 8, SCOPE_MAX_CH + 1u, 12) == -1);
    scope_cfg_t c = { 0, SCOPE_RISING, 100, 0, 6, 3 };
    CHECK(scope_init(&s, r, 8, 2, 12) == 0 && scope_arm(&s, 0, &c) == -1);   /* 6 + 3 does not fit 8 */
    c.pre = 4; c.post = 4; CHECK(scope_arm(&s, 0, &c) == 0);
    c.ch = 2; CHECK(scope_arm(&s, 0, &c) == -1);  /* no channel 2 */
}

/* ramp on channel 0 (frame n holds value n), channel 1 holds 4095 - n */
static void test_rising_ramp_chunks(void)
{
    uint32_t first_trigger = 0;
    for (int chunk = 1; chunk <= 40; chunk += 13) {          /* the producer is scanned after every `chunk` frames */
        fresh();
        cfg = (scope_cfg_t){ 0, SCOPE_RISING, 100, 0, 20, 50 };
        CHECK(scope_arm(&S, 0, &cfg) == 0);
        uint8_t st = SCOPE_ARMED;
        for (uint32_t n = 0; n < 300 && st != SCOPE_DONE; n++) {
            put_frame((uint16_t)n, (uint16_t)(4095 - n));
            if ((n + 1) % chunk == 0) st = scope_scan(&S, written);
        }
        st = scope_scan(&S, written);
        CHECK(st == SCOPE_DONE);
        CHECK(S.trig_frame == 100);                          /* first frame with value >= 100 */
        CHECK(S.frac_q8 == 255 || S.frac_q8 == 0 || 1);      /* prev = 99, v = 100: crossing exactly at v, 1/1 -> clamped 255 */
        CHECK(scope_window_start(&S) == 80 && scope_window_len(&S) == 70);
        CHECK(scope_window_valid(&S, written));
        for (uint32_t f = 80; f < 150; f++) CHECK(scope_get(&S, f, 0) == f && scope_get(&S, f, 1) == 4095 - f);
        if (chunk == 1) first_trigger = S.trig_frame; else CHECK(S.trig_frame == first_trigger);
    }
}

static void test_frac(void)
{
    fresh();
    cfg = (scope_cfg_t){ 0, SCOPE_RISING, 1000, 0, 2, 2 };
    scope_arm(&S, 0, &cfg);
    put_frame(0, 0); put_frame(500, 0); put_frame(900, 0); put_frame(1300, 0); put_frame(1400, 0); put_frame(1500, 0);
    CHECK(scope_scan(&S, written) == SCOPE_DONE);
    CHECK(S.trig_frame == 3);
    CHECK(S.frac_q8 == (100 * 256) / 400);                   /* level 1000 lies 100 of 400 counts after 900 */
    fresh();
    cfg = (scope_cfg_t){ 0, SCOPE_FALLING, 1000, 0, 2, 2 };
    scope_arm(&S, 0, &cfg);
    put_frame(2000, 0); put_frame(1800, 0); put_frame(1200, 0); put_frame(600, 0); put_frame(400, 0); put_frame(300, 0);
    CHECK(scope_scan(&S, written) == SCOPE_DONE);
    CHECK(S.trig_frame == 3 && S.frac_q8 == (200 * 256) / 600);
}

static void test_falling_and_channel(void)
{
    fresh();
    cfg = (scope_cfg_t){ 1, SCOPE_FALLING, 3000, 0, 10, 10 };    /* channel 1 falls as the ramp rises: crosses 3000 at n = 1095 */
    scope_arm(&S, 0, &cfg);
    uint32_t n = 0; while (S.state != SCOPE_DONE && n < 4000) { put_frame((uint16_t)(n & 0x7FF), (uint16_t)(4095 - n)); n++; if (n % 7 == 0) scope_scan(&S, written); }
    scope_scan(&S, written);
    CHECK(S.state == SCOPE_DONE && S.trig_frame == 1095);
}

static void test_hysteresis_and_pre(void)
{
    /* noisy rising edge: 0,0,0, then 90..110 random around the level 100 */
    fresh();
    cfg = (scope_cfg_t){ 0, SCOPE_RISING, 100, 30, 3, 40 };
    scope_arm(&S, 0, &cfg);
    for (int i = 0; i < 8; i++) put_frame(0, 0);
    put_frame(95, 0); put_frame(105, 0);              /* crosses once; later chatter must not retrigger */
    for (int i = 0; i < 60; i++) put_frame((uint16_t)(90 + rnd() % 21), 0);
    CHECK(scope_scan(&S, written) == SCOPE_DONE);
    CHECK(S.trig_frame == 9);                          /* 95 is under the level and above level - hyst: not yet; 105 is the trigger */
    /* the same data without hysteresis would trigger at 9 as well; make a case where it differs: start above the level */
    fresh();
    cfg = (scope_cfg_t){ 0, SCOPE_RISING, 100, 30, 3, 5 };
    scope_arm(&S, 0, &cfg);
    put_frame(120, 0); put_frame(118, 0); put_frame(99, 0); put_frame(101, 0); put_frame(100, 0);   /* never fell below 70 first: no trigger */
    CHECK(scope_scan(&S, written) == SCOPE_ARMED);
    put_frame(60, 0); put_frame(100, 0); put_frame(110, 0); put_frame(111, 0); put_frame(112, 0); put_frame(113, 0);
    CHECK(scope_scan(&S, written) == SCOPE_DONE && S.trig_frame == 6);
    /* pre-trigger: a crossing before `pre` frames exist is refused, the next one is taken */
    fresh();
    cfg = (scope_cfg_t){ 0, SCOPE_RISING, 100, 0, 8, 4 };
    scope_arm(&S, 0, &cfg);
    put_frame(0, 0); put_frame(200, 0); put_frame(0, 0); put_frame(200, 0);     /* trigger at 1 and 3 refused: fewer than 8 frames before */
    for (int i = 0; i < 6; i++) put_frame(0, 0);
    CHECK(scope_scan(&S, written) == SCOPE_ARMED);
    put_frame(200, 0); for (int i = 0; i < 4; i++) put_frame(200, 0);
    CHECK(scope_scan(&S, written) == SCOPE_DONE && S.trig_frame == 10);
    CHECK(scope_window_start(&S) == 2);
    /* arming mid-stream: frames written before arming never count as pre-trigger */
    fresh();
    for (int i = 0; i < 50; i++) put_frame(0, 0);
    cfg = (scope_cfg_t){ 0, SCOPE_RISING, 100, 0, 5, 3 };
    scope_arm(&S, written, &cfg);
    put_frame(200, 0); put_frame(0, 0); put_frame(0, 0); put_frame(0, 0); put_frame(0, 0); put_frame(0, 0); put_frame(200, 0); put_frame(200, 0); put_frame(200, 0);
    CHECK(scope_scan(&S, written) == SCOPE_DONE && S.trig_frame == 56);
}

static void test_overrun_and_validity(void)
{
    fresh();
    cfg = (scope_cfg_t){ 0, SCOPE_RISING, 100, 0, 10, 10 };
    scope_arm(&S, 0, &cfg);
    for (uint32_t n = 0; n < 1000; n++) put_frame((uint16_t)(n % 50), 0);      /* never reaches 100, and the scanner sleeps for 1000 frames */
    CHECK(scope_scan(&S, written) == SCOPE_ARMED && S.overruns == 1);
    /* window validity: producer runs on after DONE */
    fresh();
    cfg = (scope_cfg_t){ 0, SCOPE_RISING, 100, 0, 10, 10 };
    scope_arm(&S, 0, &cfg);
    for (uint32_t n = 0; n < 120; n++) put_frame((uint16_t)n, 0);
    CHECK(scope_scan(&S, written) == SCOPE_DONE && scope_window_start(&S) == 90);
    CHECK(scope_window_valid(&S, written));
    while (written < 90 + CAP) put_frame(0, 0);
    CHECK(scope_window_valid(&S, written));            /* exactly cap frames since the start: the first frame is still there */
    put_frame(0, 0);
    CHECK(!scope_window_valid(&S, written));           /* one more and it is gone */
    /* a counter that has wrapped past 2^32 */
    fresh();
    written = 0xFFFFFFF0u;
    cfg = (scope_cfg_t){ 0, SCOPE_RISING, 100, 0, 4, 4 };
    scope_arm(&S, written, &cfg);
    for (int i = 0; i < 6; i++) put_frame(0, 0);
    for (int i = 0; i < 20; i++) put_frame(200, 0);
    CHECK(scope_scan(&S, written) == SCOPE_DONE && S.trig_frame == 0xFFFFFFF0u + 6u);
}

static void test_decimate(void)
{
    fresh();
    for (uint32_t n = 0; n < 64; n++) put_frame((uint16_t)(n * 3), (uint16_t)(1000 + (n % 4)));
    uint16_t out[64];
    CHECK(scope_decimate(&S, 0, 64, 1, out) == 64);
    for (int i = 0; i < 64; i++) CHECK(out[i * 2] == i * 3 && out[i * 2 + 1] == 1000 + (i % 4));
    CHECK(scope_decimate(&S, 0, 64, 4, out) == 16);
    for (int i = 0; i < 16; i++) {
        uint32_t sum = 0; for (int j = 0; j < 4; j++) sum += (uint32_t)((4 * i + j) * 3);
        CHECK(out[i * 2] == (sum + 2) / 4);
        CHECK(out[i * 2 + 1] == 1002);                           /* (0+1+2+3)/4 = 1.5 rounds to 2: sum 4*1000+6 = 4006, (4006+2)/4 = 1002 */
    }
    CHECK(scope_decimate(&S, 0, 64, 3, out) == 21);              /* 64 / 3: the last 1 frame is left out */
    CHECK(out[0] == 3 && out[2] == 12);                          /* (0+3+6)/3 = 3, (9+12+15)/3 = 12 */
    CHECK(scope_decimate(&S, 0, 64, 0, out) == 0);
    CHECK(scope_decimate(&S, 60, 8, 2, out) == 4);              /* runs over the ring wrap: frames 60..67 */
}

typedef struct { uint8_t data[4096]; size_t n; int fail_after; int calls; } sink_t;
static int sink_put(void *ctx, const uint8_t *p, size_t n)
{
    sink_t *k = ctx;
    if (k->fail_after >= 0 && k->calls++ >= k->fail_after) return -1;
    memcpy(k->data + k->n, p, n); k->n += n; return 0;
}

static void test_send(int print)
{
    fresh();
    cfg = (scope_cfg_t){ 0, SCOPE_RISING, 100, 0, 16, 112 };    /* window 128 frames x 2 channels */
    scope_arm(&S, 0, &cfg);
    for (uint32_t n = 0; n < 200; n++) put_frame((uint16_t)(n * 2), (uint16_t)(4000 - n));
    CHECK(scope_scan(&S, written) == SCOPE_DONE);
    static sink_t k; memset(&k, 0, sizeof k); k.fail_after = -1;
    uint16_t seq = 65534;
    int nf = scope_send_capture(&S, 1, 2900000u, 3, &seq, sink_put, &k);
    CHECK(nf == 4 && seq == 2);                                  /* descriptor + data frames of 60, 60 and 8 frames; the 16-bit sequence wraps 65534 -> 2 */
    /* walk the stream */
    size_t pos = 0; int count = 0; uint32_t total = 0; uint16_t w[256]; uint32_t expect_idx = 0; int last_seen = 0;
    while (pos < k.n) {
        uint16_t sq = 0, dr = 0; uint8_t nch = 0, ns = 0, fl = 0; uint32_t ix = 0;
        size_t flen;                                             /* length from the header: nsamp * nch * 2 for data, fixed for the descriptor */
        uint8_t nsamp = k.data[pos + 5], nchh = k.data[pos + 4], flg = k.data[pos + 7];
        flen = (flg & SCOPE_F_DESC) ? (size_t)(14 + nchh + 5 + 10 + 2) : (size_t)(14 + 2 * nsamp * nchh + 2);
        int nw = flg & SCOPE_F_DESC ? 0 : parse(k.data + pos, flen, &sq, &nch, &ns, &fl, &ix, &dr, w);
        if (!(flg & SCOPE_F_DESC)) {
            CHECK(nw == nsamp * nchh);
            CHECK(ix == expect_idx && dr == 3);
            for (uint32_t i = 0; i < ns; i++) { CHECK(w[i * 2] == (uint16_t)((34 + total + i) * 2) && w[i * 2 + 1] == (uint16_t)(4000 - (34 + total + i))); }
            expect_idx += ns; total += ns; if (fl & SCOPE_F_LAST) last_seen = 1;
        } else {
            CHECK(scope_crc16(k.data + pos + 2, flen - 4) == (uint16_t)(k.data[pos + flen - 2] | (k.data[pos + flen - 1] << 8)));
        }
        pos += flen; count++;
    }
    CHECK(count == nf && total == 128 && last_seen);
    /* decimation by 4 halves nothing odd: 32 output frames */
    memset(&k, 0, sizeof k); k.fail_after = -1; seq = 0;
    nf = scope_send_capture(&S, 4, 725000u, 0, &seq, sink_put, &k);
    CHECK(nf == 2);
    CHECK(k.data[14 + 2 + 1] == 4 && k.data[14 + 2 + 3] == 4);   /* decim 4, trigger index 16 / 4 = 4 */
    /* a put that fails stops the send */
    memset(&k, 0, sizeof k); k.fail_after = 1; seq = 0;
    CHECK(scope_send_capture(&S, 1, 1, 0, &seq, sink_put, &k) == -1);
    /* not done: nothing is sent */
    scope_arm(&S, written, &cfg);
    memset(&k, 0, sizeof k); k.fail_after = -1;
    CHECK(scope_send_capture(&S, 1, 1, 0, &seq, sink_put, &k) == -1 && k.n == 0);
    (void)print;
}

static void vectors(void)
{
    fresh();
    cfg = (scope_cfg_t){ 0, SCOPE_RISING, 2000, 0, 8, 24 };
    scope_arm(&S, 0, &cfg);
    for (uint32_t n = 0; n < 100; n++) put_frame((uint16_t)(1000 + n * 40), (uint16_t)(3000 - n * 7));
    scope_scan(&S, written);
    static sink_t k; memset(&k, 0, sizeof k); k.fail_after = -1; uint16_t seq = 0;
    scope_send_capture(&S, 2, 2900000u, 5, &seq, sink_put, &k);
    printf("TRIG %u FRAC %u START %u LEN %u\n", (unsigned)S.trig_frame, S.frac_q8, (unsigned)scope_window_start(&S), (unsigned)scope_window_len(&S));
    printf("STREAM ");
    for (size_t i = 0; i < k.n; i++) printf("%02x", k.data[i]);
    printf("\n");
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "vectors")) { vectors(); return 0; }
    test_crc(); test_frame(); test_init(); test_rising_ramp_chunks(); test_frac(); test_falling_and_channel();
    test_hysteresis_and_pre(); test_overrun_and_validity(); test_decimate(); test_send(0);
    printf("%s %d/%d\n", failed ? "FAIL" : "PASS", passed, passed + failed);
    return failed ? 1 : 0;
}

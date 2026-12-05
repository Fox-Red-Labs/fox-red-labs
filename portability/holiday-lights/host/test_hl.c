/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 * Host tests of the holiday light engine. Build and run with host/run.sh. `test_hl --report` also prints the
 * per-mode current table (50 pixels, bright 100, cap 50, 20 s at 30 frames a second). */
#include <stdio.h>
#include <string.h>
#include "../hl.h"
#include "../hl_ws2812.h"
#include "../hl_gamma.h"
#include "../../boosterpacks/audio/halloween/ba_ws2812.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static const unsigned counts[] = { 1, 2, 3, 8, 12, 24, 50, 100, 256 };
#define NCOUNTS (sizeof counts / sizeof counts[0])

static uint32_t frame(hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *raw, hl_rgb_t *fin)
{
    hl_mode_frame(c, t, dl, raw);
    hl_finish(c, raw, fin);
    return hl_frame_current_ma(fin, c->count);
}

static void test_modes(void)
{
    static const struct { uint8_t bright, cap; } sets[] = { { 100, 50 }, { 100, 100 }, { 40, 50 }, { 100, 10 }, { 75, 33 }, { 0, 50 } };
    for (unsigned m = 0; m < HL_MODE_N; m++) {
        for (unsigned ci = 0; ci < NCOUNTS; ci++) {
            hl_t h; hl_init(&h, counts[ci]);
            h.cfg.mode = (uint8_t)m;
            for (unsigned si = 0; si < sizeof sets / sizeof sets[0]; si++) {
                h.cfg.bright = sets[si].bright; h.cfg.cap = sets[si].cap;
                uint32_t limit = 255u * sets[si].cap / 100u;
                uint32_t max_ma = (uint32_t)counts[ci] * HL_MA_PER_PIXEL * sets[si].cap / 100u + 1u;
                for (uint32_t t = 0; t < 40000u; t += 97u) {
                    hl_rgb_t a[HL_MAX_PIXELS], a2[HL_MAX_PIXELS], f1[HL_MAX_PIXELS], f2[HL_MAX_PIXELS];
                    int32_t dl = (int32_t)(t / 97u) % 60 - 3;       /* -3 (no date) up to 56 days */
                    uint32_t ma = frame(&h.cfg, t, dl, a, f1);
                    uint32_t ma2 = frame(&h.cfg, t, dl, a2, f2);
                    CHECK(memcmp(f1, f2, counts[ci] * sizeof(hl_rgb_t)) == 0);   /* deterministic */
                    CHECK(ma == ma2);
                    int over = 0;
                    for (unsigned i = 0; i < counts[ci]; i++)
                        if (f1[i].r > limit || f1[i].g > limit || f1[i].b > limit) over = 1;
                    CHECK(!over);                                                /* the cap holds */
                    CHECK(ma <= max_ma);                                         /* and so does the current */
                }
            }
        }
    }
}

static void test_other_times(void)
{
    /* animation time near the top of the 32-bit range must still produce frames inside the cap */
    for (unsigned m = 0; m < HL_MODE_N; m++) {
        hl_t h; hl_init(&h, 50); h.cfg.mode = (uint8_t)m;
        for (unsigned k = 0; k < 40; k++) {
            uint32_t t = 4294960000u + k * 313u;
            hl_rgb_t a[HL_MAX_PIXELS], f[HL_MAX_PIXELS];
            frame(&h.cfg, t, 20, a, f);
            for (unsigned i = 0; i < 50; i++) CHECK(f[i].r <= 127 && f[i].g <= 127 && f[i].b <= 127);
        }
    }
}

static void test_seed_and_motion(void)
{
    static const unsigned random_modes[] = { HL_TWINKLE, HL_SNOW, HL_PARTY, HL_CANDLE, HL_COLORS };
    for (unsigned k = 0; k < 5; k++) {
        hl_t h; hl_init(&h, 50); h.cfg.mode = (uint8_t)random_modes[k];
        int differs = 0;
        for (uint32_t t = 0; t < 5000 && !differs; t += 50) {
            hl_rgb_t a[HL_MAX_PIXELS], b[HL_MAX_PIXELS], fa[HL_MAX_PIXELS], fb[HL_MAX_PIXELS];
            h.cfg.seed = 1; frame(&h.cfg, t, 10, a, fa);
            h.cfg.seed = 2; frame(&h.cfg, t, 10, b, fb);
            if (memcmp(fa, fb, 50 * sizeof(hl_rgb_t))) differs = 1;
        }
        CHECK(differs);
    }
    /* every animated mode changes over 10 s; the still ones do not */
    for (unsigned m = 0; m < HL_MODE_N; m++) {
        hl_t h; hl_init(&h, 50); h.cfg.mode = (uint8_t)m;
        hl_rgb_t first[HL_MAX_PIXELS], a[HL_MAX_PIXELS], f[HL_MAX_PIXELS];
        frame(&h.cfg, 0, 20, a, first);
        int moved = 0, lit = 0;
        for (uint32_t t = 100; t < 10000; t += 100) {
            frame(&h.cfg, t, 20, a, f);
            if (memcmp(first, f, 50 * sizeof(hl_rgb_t))) moved = 1;
            for (unsigned i = 0; i < 50; i++) if (f[i].r | f[i].g | f[i].b) lit = 1;
        }
        CHECK(lit);
        if (m == HL_WARM) CHECK(!moved); else CHECK(moved);
    }
}

static void test_color_setting(void)
{
    hl_t h; hl_init(&h, 8); h.cfg.mode = HL_WARM; h.cfg.has_color = 1; h.cfg.color = (hl_rgb_t){ 0, 0, 255 };
    hl_rgb_t a[HL_MAX_PIXELS], f[HL_MAX_PIXELS];
    frame(&h.cfg, 0, 0, a, f);
    CHECK(f[0].r == 0 && f[0].g == 0 && f[0].b == 127);
    h.cfg.bright = 100; h.cfg.cap = 100; frame(&h.cfg, 0, 0, a, f);
    CHECK(f[3].b == 255);
}

static void test_current(void)
{
    hl_rgb_t w[10];
    for (int i = 0; i < 10; i++) w[i] = (hl_rgb_t){ 255, 255, 255 };
    CHECK(hl_frame_current_ma(w, 10) == 600);                /* 60 mA per full-white pixel */
    for (int i = 0; i < 10; i++) w[i] = (hl_rgb_t){ 255, 0, 0 };
    CHECK(hl_frame_current_ma(w, 10) == 200);                /* one channel is a third */
    hl_t h; hl_init(&h, 48); h.cfg.mode = HL_WARM; h.cfg.has_color = 1; h.cfg.color = (hl_rgb_t){ 255, 255, 255 };
    hl_render(&h, 0);
    /* 48 white pixels at the default cap of 50 percent: 127 on each channel, 127*3*48*60/765 = 1434 mA */
    CHECK(hl_current_ma(&h) == 1434);
    CHECK(hl_current_ma(&h) <= 48u * 60u / 2u);
}

static void test_calendar(void)
{
    CHECK(hl_days_from_civil(1970, 1, 1) == 0);
    CHECK(hl_days_from_civil(2000, 3, 1) == 11017);
    CHECK(hl_days_until_xmas(hl_days_from_civil(2026, 11, 11)) == 44);
    CHECK(hl_days_until_xmas(hl_days_from_civil(2026, 12, 24)) == 1);
    CHECK(hl_days_until_xmas(hl_days_from_civil(2026, 12, 25)) == 0);
    CHECK(hl_days_until_xmas(hl_days_from_civil(2026, 12, 26)) == 364);
    CHECK(hl_days_until_xmas(hl_days_from_civil(2027, 1, 1)) == 358);
    CHECK(hl_days_until_xmas(hl_days_from_civil(2027, 12, 25)) == 0);
    CHECK(hl_days_until_xmas(hl_days_from_civil(2028, 12, 26)) == 364);   /* 2029 is not a leap year */
    CHECK(hl_days_until_xmas(hl_days_from_civil(2027, 12, 26)) == 365);   /* Feb 29 2028 is in between */
    hl_t h; hl_init(&h, 10);
    CHECK(hl_set_date(&h, 2026, 2, 29) == -1);
    CHECK(hl_set_date(&h, 2028, 2, 29) == 0);
    CHECK(hl_set_date(&h, 2026, 13, 1) == -1);
    CHECK(hl_set_date(&h, 2026, 4, 31) == -1);
}

static int lit_count(const hl_t *h)
{
    int n = 0;
    for (unsigned i = 0; i < h->cfg.count; i++) if (h->px[i].r | h->px[i].g | h->px[i].b) n++;
    return n;
}

static void test_countdown(void)
{
    static const struct { int y, m, d, days; } cases[] = { { 2026, 12, 8, 17 }, { 2026, 12, 24, 1 }, { 2026, 11, 26, 29 }, { 2026, 12, 1, 24 } };
    for (unsigned k = 0; k < 4; k++) {
        hl_t h; hl_init(&h, 50); h.cfg.mode = HL_COUNTDOWN; h.cfg.cap = 100;
        hl_set_date(&h, cases[k].y, cases[k].m, cases[k].d);
        hl_render(&h, 0);
        CHECK(lit_count(&h) == cases[k].days);               /* pixels lit = days left */
        hl_render(&h, 800);                                  /* the breathing pixel stays lit */
        CHECK(lit_count(&h) == cases[k].days);
    }
    hl_t h; hl_init(&h, 24); h.cfg.mode = HL_COUNTDOWN; hl_set_date(&h, 2026, 11, 11); hl_render(&h, 0);
    CHECK(lit_count(&h) == 24);                              /* more days than pixels: the ring is full */
    /* the date moves on at midnight: 23:59 on Dec 8, then one minute later */
    hl_init(&h, 50); h.cfg.mode = HL_COUNTDOWN; h.cfg.cap = 100; hl_set_date(&h, 2026, 12, 8); hl_set_time(&h, 23, 59);
    hl_render(&h, 0); CHECK(lit_count(&h) == 17);
    hl_render(&h, 61000); CHECK(lit_count(&h) == 16);
    /* no date: only the first pixel blinks */
    hl_init(&h, 50); h.cfg.mode = HL_COUNTDOWN; hl_render(&h, 0); hl_render(&h, 500); CHECK(lit_count(&h) == 1);
    hl_render(&h, 1000); CHECK(lit_count(&h) == 0);
}

static void test_schedule(void)
{
    hl_t h; hl_init(&h, 10); h.cfg.mode = HL_WARM;
    char r[160];
    CHECK(hl_command(&h, "sched 17:00 23:00", r, sizeof r) == 0);
    hl_render(&h, 0); CHECK(lit_count(&h) == 10);            /* no clock yet: the schedule waits */
    hl_command(&h, "time 16:59", r, sizeof r);
    hl_render(&h, 1000); CHECK(lit_count(&h) == 0);
    hl_render(&h, 61000); CHECK(lit_count(&h) == 10);        /* 17:00 */
    hl_command(&h, "time 22:59", r, sizeof r);
    hl_render(&h, 62000); CHECK(lit_count(&h) == 10);
    hl_render(&h, 62000 + 61000); CHECK(lit_count(&h) == 0); /* 23:00 */
    /* a window across midnight: 22:00 to 06:00 */
    hl_command(&h, "sched 22:00 06:00", r, sizeof r);
    hl_command(&h, "time 23:30", r, sizeof r); hl_render(&h, 200000); CHECK(lit_count(&h) == 10);
    hl_command(&h, "time 03:00", r, sizeof r); hl_render(&h, 201000); CHECK(lit_count(&h) == 10);
    hl_command(&h, "time 12:00", r, sizeof r); hl_render(&h, 202000); CHECK(lit_count(&h) == 0);
    hl_command(&h, "sched off", r, sizeof r); hl_render(&h, 203000); CHECK(lit_count(&h) == 10);
}

static void test_clock_wrap(void)
{
    /* now_ms wrapping through 2^32 does not lose or invent time */
    hl_t h; hl_init(&h, 10); h.cfg.mode = HL_WARM; hl_set_time(&h, 12, 0);
    hl_render(&h, 4294967000u);
    hl_render(&h, 4294967000u + 3000u);                      /* wraps */
    CHECK(h.day_ms == 12u * 3600000u + 3000u);
    hl_t g; hl_init(&g, 10); g.cfg.speed = 200;
    hl_render(&g, 1000); hl_render(&g, 2000);
    CHECK(g.phase_ms == 2000u);                              /* 1 s elapsed at twice the speed */
}

static void test_commands(void)
{
    hl_t h; hl_init(&h, 50);
    char r[200];
    CHECK(hl_command(&h, "mode candy", r, sizeof r) == 0 && h.cfg.mode == HL_CANDY && !strcmp(r, "ok mode=candy\n"));
    CHECK(hl_command(&h, "MODE Rainbow", r, sizeof r) == 0 && h.cfg.mode == HL_RAINBOW);
    CHECK(hl_command(&h, "mode 9", r, sizeof r) == 0 && h.cfg.mode == HL_PARTY);
    CHECK(hl_command(&h, "mode 10", r, sizeof r) == 0 && h.cfg.mode == HL_COLORS && !strcmp(r, "ok mode=colors\n"));
    CHECK(hl_command(&h, "mode 11", r, sizeof r) == 0 && h.cfg.mode == HL_GREENWHITE && !strcmp(r, "ok mode=greenwhite\n"));
    CHECK(hl_command(&h, "mode bluewhite", r, sizeof r) == 0 && h.cfg.mode == HL_BLUEWHITE);
    CHECK(hl_command(&h, "mode unicorn", r, sizeof r) == 0 && h.cfg.mode == HL_UNICORN);
    CHECK(hl_command(&h, "mode police", r, sizeof r) == 0 && h.cfg.mode == HL_POLICE);
    CHECK(hl_command(&h, "mode shimmer", r, sizeof r) == 0 && h.cfg.mode == HL_SHIMMER);
    CHECK(hl_command(&h, "mode starlight", r, sizeof r) == 0 && h.cfg.mode == HL_STARLIGHT);
    CHECK(hl_command(&h, "mode northstar", r, sizeof r) == 0 && h.cfg.mode == HL_NORTHSTAR);
    CHECK(hl_command(&h, "mode 25", r, sizeof r) == -1);
    CHECK(hl_command(&h, "pal 00ff00 ffffff", r, sizeof r) == 0 && h.cfg.npal == 2 && h.cfg.pal[1].b == 255 && !strcmp(r, "ok pal=00ff00,ffffff\n"));
    CHECK(hl_command(&h, "pal #ff2878 8c00ff 003cff", r, sizeof r) == 0 && h.cfg.npal == 3 && h.cfg.pal[0].g == 0x28);
    CHECK(hl_command(&h, "pal", r, sizeof r) == -1 && h.cfg.npal == 3);
    CHECK(hl_command(&h, "pal 112233 445566 778899 aabbcc ddeeff", r, sizeof r) == -1 && h.cfg.npal == 3);
    CHECK(hl_command(&h, "pal 12345", r, sizeof r) == -1);
    CHECK(hl_command(&h, "pal 1234567", r, sizeof r) == -1);
    CHECK(hl_command(&h, "mode 9", r, sizeof r) == 0);
    CHECK(hl_command(&h, "mode candyx", r, sizeof r) == -1 && h.cfg.mode == HL_PARTY);
    CHECK(hl_command(&h, "next", r, sizeof r) == 0 && h.cfg.mode == HL_COLORS);
    CHECK(hl_command(&h, "next", r, sizeof r) == 0 && h.cfg.mode == HL_GREENWHITE);
    CHECK(hl_command(&h, "next", r, sizeof r) == 0 && h.cfg.mode == HL_BLUEWHITE);
    CHECK(hl_command(&h, "next", r, sizeof r) == 0 && h.cfg.mode == HL_UNICORN);
    CHECK(hl_command(&h, "mode northstar", r, sizeof r) == 0);
    CHECK(hl_command(&h, "next", r, sizeof r) == 0 && h.cfg.mode == HL_WARM);
    CHECK(hl_command(&h, "prev", r, sizeof r) == 0 && h.cfg.mode == HL_NORTHSTAR);
    CHECK(hl_command(&h, "mode unicorn", r, sizeof r) == 0);
    CHECK(hl_command(&h, "prev", r, sizeof r) == 0 && h.cfg.mode == HL_BLUEWHITE);
    CHECK(hl_command(&h, "prev", r, sizeof r) == 0 && h.cfg.mode == HL_GREENWHITE);
    CHECK(hl_command(&h, "prev", r, sizeof r) == 0 && h.cfg.mode == HL_COLORS);
    CHECK(hl_command(&h, "prev", r, sizeof r) == 0 && h.cfg.mode == HL_PARTY);
    /* no date: next and prev (the button) step over countdown, which would show one blinking pixel */
    CHECK(hl_command(&h, "mode candle", r, sizeof r) == 0 && hl_command(&h, "next", r, sizeof r) == 0 && h.cfg.mode == HL_PARTY);
    CHECK(hl_command(&h, "prev", r, sizeof r) == 0 && h.cfg.mode == HL_CANDLE);
    CHECK(hl_command(&h, "mode countdown", r, sizeof r) == 0 && h.cfg.mode == HL_COUNTDOWN);   /* by name it still works */
    {
        hl_t d; hl_init(&d, 50);
        CHECK(hl_command(&d, "date 2026-12-01", r, sizeof r) == 0 && hl_command(&d, "mode candle", r, sizeof r) == 0);
        CHECK(hl_command(&d, "next", r, sizeof r) == 0 && d.cfg.mode == HL_COUNTDOWN);
    }
    CHECK(hl_command(&h, "mode party", r, sizeof r) == 0);
    CHECK(hl_command(&h, "bright 40", r, sizeof r) == 0 && h.cfg.bright == 40);
    CHECK(hl_command(&h, "bright 101", r, sizeof r) == -1 && h.cfg.bright == 40);
    CHECK(hl_command(&h, "bright 90", r, sizeof r) == 0 && strstr(r, "cap is 50"));
    CHECK(hl_command(&h, "cap 30", r, sizeof r) == 0 && h.cfg.cap == 30);
    CHECK(hl_command(&h, "color ff8000", r, sizeof r) == 0 && h.cfg.has_color && h.cfg.color.r == 255 && h.cfg.color.g == 128 && h.cfg.color.b == 0);
    CHECK(hl_command(&h, "color #00FF7f", r, sizeof r) == 0 && h.cfg.color.g == 255 && h.cfg.color.b == 127);
    CHECK(hl_command(&h, "color ff80", r, sizeof r) == -1);
    CHECK(hl_command(&h, "color ff800z", r, sizeof r) == -1);
    CHECK(hl_command(&h, "color off", r, sizeof r) == 0 && !h.cfg.has_color);
    CHECK(hl_command(&h, "count 24", r, sizeof r) == 0 && h.cfg.count == 24);
    CHECK(hl_command(&h, "count 0", r, sizeof r) == -1 && h.cfg.count == 24);
    CHECK(hl_command(&h, "count 100000", r, sizeof r) == -1);
    CHECK(hl_command(&h, "speed 150", r, sizeof r) == 0 && h.cfg.speed == 150);
    CHECK(hl_command(&h, "speed 5", r, sizeof r) == -1);
    CHECK(hl_command(&h, "seed 77", r, sizeof r) == 0 && h.cfg.seed == 77);
    CHECK(hl_command(&h, "order rgb", r, sizeof r) == 0 && h.cfg.order == HL_ORDER_RGB);
    CHECK(hl_command(&h, "order xyz", r, sizeof r) == -1);
    CHECK(hl_command(&h, "date 2026-12-08", r, sizeof r) == 0 && h.cfg.has_date && strstr(r, "17"));
    memset(r, 'X', sizeof r);                                                       /* a good date still ends the reply with a NUL */
    CHECK(hl_command(&h, "date 2026-12-08", r, sizeof r) == 0 && strlen(r) < sizeof r && strstr(r, "17") && r[strlen(r) - 1] == '\n');
    memset(r, 'X', sizeof r);
    CHECK(hl_command(&h, "date 2026-02-30", r, sizeof r) == -1 && strlen(r) < sizeof r);
    CHECK(hl_command(&h, "date 2026/12/08", r, sizeof r) == -1);
    CHECK(hl_command(&h, "time 25:00", r, sizeof r) == -1);
    CHECK(hl_command(&h, "sched 17:00", r, sizeof r) == -1);
    CHECK(hl_command(&h, "status", r, sizeof r) == 0 && strstr(r, "mode=party") && strstr(r, "count=24"));
    CHECK(hl_command(&h, "modes", r, sizeof r) == 0 && strstr(r, "9=party"));
    CHECK(hl_command(&h, "help", r, sizeof r) == 0);
    CHECK(hl_command(&h, "", r, sizeof r) == -1);
    CHECK(hl_command(&h, "   \r\n", r, sizeof r) == -1);
    CHECK(hl_command(&h, "dance", r, sizeof r) == -1 && !strncmp(r, "err", 3));
    CHECK(hl_command(&h, "mode candy\r\n", r, sizeof r) == 0);                    /* line ends from a terminal */
    CHECK(hl_command(&h, "mode candy extra", r, sizeof r) == -1);
    char tiny[6];
    CHECK(hl_command(&h, "status", tiny, sizeof tiny) == 0 && strlen(tiny) == 5); /* a small reply buffer is cut, not overrun */
}

static void test_gamma(void)
{
    int mono = 1;
    for (int i = 1; i < 256; i++) if (hl_gamma_tab[i] < hl_gamma_tab[i - 1]) mono = 0;
    CHECK(mono && hl_gamma_tab[0] == 0 && hl_gamma_tab[255] == 255 && hl_gamma_tab[1] == 1);
    CHECK(hl_gamma_tab[128] == 49);                                              /* 255 * 0.5^2.4 */
}

static void test_encoder(void)
{
    hl_rgb_t px[5];
    uint8_t rgb3[5][3];
    for (int i = 0; i < 5; i++) {
        px[i] = (hl_rgb_t){ (uint8_t)(i * 53 + 7), (uint8_t)(i * 29 + 200), (uint8_t)(255 - i * 61) };
        rgb3[i][0] = px[i].r; rgb3[i][1] = px[i].g; rgb3[i][2] = px[i].b;
    }
    uint8_t a[HL_WS_FRAME_BYTES(5)], b[BA_WS_FRAME_BYTES(5)];
    hl_ws2812_encode(px, 5, HL_ORDER_GRB, a);
    ba_ws2812_encode((const uint8_t (*)[3])rgb3, 5, b);
    CHECK(sizeof a == sizeof b && memcmp(a, b, sizeof a) == 0);                  /* same bytes as the Halloween ring driver */
    /* RGB order puts red's bits first: red = 0x80 starts 110 100 100 ... */
    hl_rgb_t one = { 0x80, 0, 0 };
    uint8_t o[HL_WS_FRAME_BYTES(1)];
    hl_ws2812_encode(&one, 1, HL_ORDER_RGB, o);
    CHECK(o[0] == 0xD2 && o[1] == 0x49 && o[2] == 0x24);                         /* 1 0 0 0 0 0 0 0 -> 110 100 100 100 100 100 100 100 */
    hl_ws2812_encode(&one, 1, HL_ORDER_GRB, o);
    CHECK(o[0] == 0x92 && o[3] == 0xD2);                                         /* green byte (0) first, then red */
    CHECK(o[HL_WS_FRAME_BYTES(1) - 1] == 0 && o[HL_WS_FRAME_BYTES(1) - 2] == 0); /* the line ends low */
}

static void report(void)
{
    printf("mode        avg_mA  max_mA  (50 pixels, bright 100, cap 50, 20 s at 30 fps, seed 12345)\n");
    for (unsigned m = 0; m < HL_MODE_N; m++) {
        hl_t h; hl_init(&h, 50); h.cfg.mode = (uint8_t)m;
        hl_set_date(&h, 2026, 12, 8);
        uint64_t sum = 0; uint32_t mx = 0, n = 0;
        for (uint32_t t = 0; t < 20000; t += 33) {
            hl_render(&h, t);
            uint32_t ma = hl_current_ma(&h);
            sum += ma; if (ma > mx) mx = ma; n++;
        }
        printf("%-10s %7u %7u\n", hl_mode_name(m), (unsigned)(sum / n), mx);
    }
}

int main(int argc, char **argv)
{
    test_modes(); test_other_times(); test_seed_and_motion(); test_color_setting(); test_current(); test_calendar();
    test_countdown(); test_schedule(); test_clock_wrap(); test_commands(); test_gamma(); test_encoder();
    if (argc > 1 && !strcmp(argv[1], "--report")) report();
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}

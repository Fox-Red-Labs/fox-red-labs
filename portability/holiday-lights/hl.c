/* SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026 Fox Red Labs. All rights reserved. BSD-3-Clause.
 * Holiday light show engine: see hl.h. Integer maths only. */
#include "hl.h"
#include "hl_gamma.h"

/* ---- small helpers ------------------------------------------------------------------------------------------ */

static uint32_t hash32(uint32_t x)           /* lowbias32 */
{
    x ^= x >> 16; x *= 0x7feb352dU;
    x ^= x >> 15; x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

static uint32_t hash3(uint32_t seed, uint32_t a, uint32_t b)
{
    return hash32(seed ^ hash32(a * 0x9E3779B9U + hash32(b + 0x7F4A7C15U)));
}

static uint8_t mul8(uint8_t v, uint32_t s)   /* v * s / 255, s 0 to 255 */
{
    return (uint8_t)((v * s + 127u) / 255u);
}

static hl_rgb_t rgb(uint8_t r, uint8_t g, uint8_t b) { hl_rgb_t c = { r, g, b }; return c; }

static hl_rgb_t scale(hl_rgb_t c, uint32_t s)
{
    return rgb(mul8(c.r, s), mul8(c.g, s), mul8(c.b, s));
}

static hl_rgb_t wheel(uint32_t h)            /* full-saturation color wheel, h 0 to 255 */
{
    h &= 255u;
    if (h < 85u) return rgb((uint8_t)(255u - 3u * h), (uint8_t)(3u * h), 0);
    if (h < 170u) { h -= 85u; return rgb(0, (uint8_t)(255u - 3u * h), (uint8_t)(3u * h)); }
    h -= 170u;
    return rgb((uint8_t)(3u * h), 0, (uint8_t)(255u - 3u * h));
}

static uint32_t ease(uint32_t x)             /* smoothstep, 0 to 255 in and out */
{
    return (x * x * (765u - 2u * x)) / 65025u;
}

/* Smooth value noise in time: 0 to 255, a new random value every `period_ms`, eased between them. */
static uint32_t vnoise(uint32_t seed, uint32_t key, uint32_t t, uint32_t period_ms)
{
    uint32_t k = t / period_ms, f = (t % period_ms) * 255u / period_ms;
    uint32_t a = hash3(seed, key, k) & 255u, b = hash3(seed, key, k + 1u) & 255u;
    uint32_t e = ease(f);
    return (a * (255u - e) + b * e) / 255u;
}

static uint32_t umin(uint32_t a, uint32_t b) { return a < b ? a : b; }

/* ---- modes -------------------------------------------------------------------------------------------------- */

/* Colors here are before the gamma step, so they are perceptual: (255, 200, 110) leaves the driver as about
 * (255, 142, 34), the 2700 K tungsten look. */
#define WARM_WHITE rgb(255, 200, 110)

static hl_rgb_t base_color(const hl_cfg_t *c, hl_rgb_t dflt) { return c->has_color ? c->color : dflt; }

static void m_warm(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)t; (void)dl;
    hl_rgb_t col = base_color(c, WARM_WHITE);
    for (unsigned i = 0; i < c->count; i++) o[i] = col;
}

static void m_candy(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    uint32_t step = (t / 150u) % 6u;
    for (unsigned i = 0; i < c->count; i++)
        o[i] = ((i + 6u - step) % 6u) < 3u ? rgb(255, 0, 0) : rgb(255, 245, 235);
}

static void m_twinkle(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    const uint32_t cyc = 1800u;
    hl_rgb_t col = base_color(c, rgb(255, 214, 150));
    for (unsigned i = 0; i < c->count; i++) {
        uint32_t u = t + hash3(c->seed, i, 99u) % cyc, slot = u / cyc, p = u % cyc;
        uint32_t h = hash3(c->seed, i, slot + 1000u);
        uint32_t level = 95u;                          /* a dim warm glow between sparkles, like unlit bulbs */
        if ((h & 7u) < 3u) {                           /* 3 in 8 pixels sparkle each cycle */
            uint32_t dur = 600u + (h >> 8) % 600u;
            if (p < dur) {
                uint32_t q = dur / 4u;
                uint32_t env = p < q ? p * 255u / q : (dur - p) * 255u / (dur - q);
                level = 95u + env * (255u - 95u) / 255u;
            }
        }
        o[i] = scale(col, level);
    }
}

static void m_snow(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    unsigned n = c->count, flakes = n / 6u ? n / 6u : 1u;
    uint8_t lvl[HL_MAX_PIXELS];
    for (unsigned i = 0; i < n; i++) lvl[i] = 0;
    uint64_t span = (uint64_t)n * 256u;
    for (unsigned j = 0; j < flakes; j++) {
        uint32_t h = hash3(c->seed, j, 7u);
        uint32_t v = 8u + h % 18u;                     /* pixels per second */
        uint32_t bright = 200u + (h >> 12) % 56u;
        uint64_t start = (uint64_t)((h >> 5) % n) * 256u;
        uint64_t trav = ((uint64_t)t * v * 256u / 1000u) % span;
        uint32_t pos = (uint32_t)((start + span - trav) % span);   /* falling toward pixel 0 */
        unsigned p = pos >> 8, f = pos & 255u;
        /* the flake sits at p + f/256; it falls toward pixel 0, so the tail trails behind it at higher indexes.
         * dist is the pixel's distance behind the head in 1/256 pixel: bright at 0, gone by 3 pixels. */
        for (unsigned k = 0; k < 4; k++) {
            int32_t dist = (int32_t)(k * 256u) - (int32_t)f;
            uint32_t w = dist < 0 ? (uint32_t)(256 + dist) * 255u / 256u : (uint32_t)(768 - dist) * 255u / 768u;
            uint32_t v = w * bright / 255u;
            unsigned idx = (p + k) % n;
            if (v > lvl[idx]) lvl[idx] = (uint8_t)v;
        }
    }
    for (unsigned i = 0; i < n; i++) {
        hl_rgb_t flake = scale(rgb(205, 225, 255), lvl[i]);
        o[i] = rgb(flake.r, flake.g, (uint8_t)(flake.b > 12u ? flake.b : 12u));
    }
}

static void m_chase(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    uint32_t step = (t / 220u) % 4u;
    for (unsigned i = 0; i < c->count; i++)
        o[i] = ((i + step) % 4u) < 2u ? rgb(255, 0, 0) : rgb(0, 200, 20);
}

/* Two colors on alternate pixels that swap places every 120 ms at speed 100: a fast flash in team colors
 * (green and white, blue and white). `speed` scales it like every mode. */
static void two_flash(const hl_cfg_t *c, uint32_t t, hl_rgb_t a, hl_rgb_t b, hl_rgb_t *o)
{
    uint32_t step = (t / 120u) & 1u;
    for (unsigned i = 0; i < c->count; i++) o[i] = ((i + step) & 1u) ? a : b;
}
static void m_greenwhite(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o) { (void)dl; two_flash(c, t, rgb(0, 255, 0), rgb(255, 255, 255), o); }
static void m_bluewhite(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o) { (void)dl; two_flash(c, t, rgb(0, 60, 255), rgb(255, 255, 255), o); }

/* Pink, purple and blue on every third pixel, stepping one place every 120 ms at speed 100. */
static void m_unicorn(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    static const hl_rgb_t pal[3] = { { 255, 40, 120 }, { 140, 0, 255 }, { 0, 60, 255 } };
    uint32_t step = (t / 120u) % 3u;
    for (unsigned i = 0; i < c->count; i++) o[i] = pal[(i + step) % 3u];
}

/* The palette of flash, stripes and fade: `pal` sets 1 to 4 colors; none set means red and green. */
static unsigned palette(const hl_cfg_t *c, hl_rgb_t *p)
{
    if (c->npal == 0u) { p[0] = rgb(255, 0, 0); p[1] = rgb(0, 200, 20); return 2u; }
    unsigned n = c->npal > 4u ? 4u : c->npal;
    for (unsigned k = 0; k < n; k++) p[k] = c->pal[k];
    if (n == 1u) { p[1] = rgb(0, 0, 0); n = 2u; }          /* one color flashes against dark */
    return n;
}
/* Palette colors on neighboring pixels, each stepping one place every 150 ms. */
static void m_flash(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl; hl_rgb_t p[4]; unsigned n = palette(c, p);
    uint32_t step = (t / 150u) % n;
    for (unsigned i = 0; i < c->count; i++) o[i] = p[(i + step) % n];
}
/* Bands of 4 pixels per palette color, moving along the string one pixel every 70 ms. */
static void m_stripes(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl; hl_rgb_t p[4]; unsigned n = palette(c, p);
    uint32_t sh = t / 70u;
    for (unsigned i = 0; i < c->count; i++) o[i] = p[((i + sh) / 4u) % n];
}
/* The whole string fades from one palette color to the next, 1.5 s each. */
static void m_fade(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl; hl_rgb_t p[4]; unsigned n = palette(c, p);
    const uint32_t per = 1500u;
    uint32_t k = (t / per) % n, f = (t % per) * 255u / per;
    hl_rgb_t a = p[k], b = p[(k + 1u) % n];
    hl_rgb_t col = rgb((uint8_t)((a.r * (255u - f) + b.r * f) / 255u), (uint8_t)((a.g * (255u - f) + b.g * f) / 255u),
                       (uint8_t)((a.b * (255u - f) + b.b * f) / 255u));
    for (unsigned i = 0; i < c->count; i++) o[i] = col;
}
/* Police lights: the first half strobes red three times, then the second half strobes blue three times. */
static void m_police(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    uint32_t ph = t % 900u, side = ph / 450u, q = ph % 450u;
    int lit = q < 390u && (q % 130u) < 70u;
    unsigned half = c->count / 2u;
    for (unsigned i = 0; i < c->count; i++) {
        int mine = side == 0u ? i < half : i >= half;
        o[i] = (mine && lit) ? (side == 0u ? rgb(255, 0, 0) : rgb(0, 40, 255)) : rgb(0, 0, 0);
    }
}

/* Shooting star: a bright head with a fading tail runs the string, then a dark pause. Color 1 of the palette if set. */
static void m_comet(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    const unsigned tail = 14u;
    hl_rgb_t col = c->npal ? c->pal[0] : rgb(235, 240, 255);
    uint32_t run = (uint32_t)c->count + tail + 20u;          /* the extra 20 steps are the pause before the next star */
    uint32_t head = (t / 25u) % run;
    for (unsigned i = 0; i < c->count; i++) {
        uint32_t lvl = 0;
        if (head >= i && head - i < tail) { uint32_t k = tail - (head - i); lvl = k * k * 255u / (tail * tail); }
        o[i] = scale(col, lvl);
    }
}
/* Red and green on alternate pixels that swap places with a one-second crossfade every four seconds. */
static void m_redgreen(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    const hl_rgb_t a = rgb(255, 0, 0), b = rgb(0, 190, 20);
    uint32_t cyc = t % 8000u, f;                            /* 0..3000 hold, 3000..4000 fade, 4000..7000 hold, 7000..8000 fade back */
    f = cyc < 3000u ? 0u : cyc < 4000u ? (cyc - 3000u) * 255u / 1000u : cyc < 7000u ? 255u : (8000u - cyc) * 255u / 1000u;
    f = ease(f);
    for (unsigned i = 0; i < c->count; i++) {
        hl_rgb_t x = (i & 1u) ? a : b, y = (i & 1u) ? b : a;
        o[i] = rgb((uint8_t)((x.r * (255u - f) + y.r * f) / 255u), (uint8_t)((x.g * (255u - f) + y.g * f) / 255u),
                   (uint8_t)((x.b * (255u - f) + y.b * f) / 255u));
    }
}
/* Subtle: the palette in long bands, the whole string breathing slowly between 35 and 100 percent (8 s). */
static void m_glow(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl; hl_rgb_t p[4]; unsigned n = c->npal ? palette(c, p) : (p[0] = WARM_WHITE, 1u);
    if (c->npal == 1u) n = 1u;                                 /* one color glows alone, no dark partner */
    uint32_t ph = t % 8000u, tri = ph < 4000u ? ph * 255u / 4000u : (8000u - ph) * 255u / 4000u;
    uint32_t lvl = 90u + ease(tri) * 165u / 255u;
    unsigned band = c->count / n ? c->count / n : 1u;
    for (unsigned i = 0; i < c->count; i++) o[i] = scale(p[(i / band) % n], lvl);
}
/* Subtle: dim warm light with a rare, slow twinkle on about one pixel in eight. */
static void m_starlight(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    const uint32_t cyc = 5000u;
    hl_rgb_t base = scale(base_color(c, WARM_WHITE), 70u), star = rgb(255, 235, 200);
    for (unsigned i = 0; i < c->count; i++) {
        uint32_t u = t + hash3(c->seed, i, 9u) % cyc, slot = u / cyc, p = u % cyc;
        uint32_t env = 0;
        if ((hash3(c->seed, i, slot + 500u) & 7u) == 0u) { uint32_t tri = p < cyc / 2u ? p * 255u / (cyc / 2u) : (cyc - p) * 255u / (cyc / 2u); env = ease(tri); }
        o[i] = rgb((uint8_t)((base.r * (255u - env) + star.r * env) / 255u), (uint8_t)((base.g * (255u - env) + star.g * env) / 255u),
                   (uint8_t)((base.b * (255u - env) + star.b * env) / 255u));
    }
}
/* Subtle: a low orange glow, each pixel flickering slowly on its own like coals. */
static void m_embers(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    hl_rgb_t col = base_color(c, rgb(255, 70, 0));
    for (unsigned i = 0; i < c->count; i++) o[i] = scale(col, 60u + vnoise(c->seed, i, t, 400u + (i % 7u) * 60u) * 140u / 255u);
}
/* Subtle: warm white at about three quarters with brief, tiny sparkles. */
static void m_shimmer(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    hl_rgb_t base = scale(base_color(c, WARM_WHITE), 190u);
    for (unsigned i = 0; i < c->count; i++) {
        uint32_t slot = t / 180u, h = hash3(c->seed, i, slot);
        o[i] = (h % 23u) == 0u ? rgb(255, 250, 240) : base;
    }
}

/* North Star, for a string that runs up one side of a door and down the other: light climbs both sides from the
 * bottom (2.5 s), blue at the bottom turning white and then gold near the top, where a star twinkles at the meeting
 * point; then it holds and climbs again (4 s in all). Height of pixel i is its distance from the nearer end. */
static void m_northstar(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    unsigned n = c->count, half = n / 2u ? n / 2u : 1u;
    uint32_t ph = t % 4000u, front = ph >= 2500u ? 256u : ph * 256u / 2500u;      /* 0..256 of the height */
    for (unsigned i = 0; i < n; i++) {
        unsigned h = i < half ? i : n - 1u - i;
        uint32_t f = (uint32_t)h * 256u / half;                                    /* 0 bottom .. ~255 top */
        hl_rgb_t col;
        if (f < 150u) { uint32_t k = f * 255u / 150u; col = rgb((uint8_t)(k), (uint8_t)(50u + k * 205u / 255u), 255); }
        else { uint32_t k = (f - 150u) * 255u / 106u; if (k > 255u) k = 255u; col = rgb(255, (uint8_t)(255u - k * 55u / 255u), (uint8_t)(255u - k * 195u / 255u)); }
        if (h + 3u >= half) {                                                      /* the star: top three pixels of each side */
            o[i] = scale(rgb(255, 225, 130), 170u + vnoise(c->seed, i, t, 260u) * 85u / 255u);
        } else if (f <= front) {
            uint32_t edge = front - f < 24u ? 120u + (front - f) * 135u / 24u : 255u;  /* the climbing front is a little softer */
            o[i] = scale(col, edge);
        } else {
            o[i] = rgb(0, 0, 28);                                                  /* not reached yet: night blue */
        }
    }
}

static void m_rainbow(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    for (unsigned i = 0; i < c->count; i++) o[i] = wheel((uint32_t)i * 256u / c->count + t / 60u);
}

static void m_breathe(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    uint32_t x = t % 5000u, tri = x < 2500u ? x * 255u / 2500u : (5000u - x) * 255u / 2500u;
    uint32_t level = 13u + ease(tri) * 242u / 255u;
    hl_rgb_t col = scale(base_color(c, WARM_WHITE), level);
    for (unsigned i = 0; i < c->count; i++) o[i] = col;
}

static void m_candle(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    hl_rgb_t col = base_color(c, rgb(255, 185, 80));
    uint32_t g = vnoise(c->seed, 1u, t, 70u);          /* the whole string flickers together... */
    for (unsigned i = 0; i < c->count; i++) {
        uint32_t p = vnoise(c->seed, 100u + i, t, 110u); /* ...with a little of its own */
        uint32_t lvl = 105u + (g * 2u / 3u + p / 3u) * 150u / 255u;
        hl_rgb_t d = scale(col, lvl);
        d.g = mul8(d.g, lvl);                           /* dimmer means redder */
        d.b = mul8(d.b, lvl);
        o[i] = d;
    }
}

static void m_countdown(const hl_cfg_t *c, uint32_t t, int32_t days_left, hl_rgb_t *o)
{
    unsigned n = c->count;
    for (unsigned i = 0; i < n; i++) o[i] = rgb(0, 0, 0);
    if (days_left < 0) {                                /* no date yet: first pixel blinks amber */
        if ((t / 500u) & 1u) o[0] = rgb(255, 120, 0);
        return;
    }
    if (days_left == 0) {                               /* Christmas: red and green flash */
        for (unsigned i = 0; i < n; i++)
            o[i] = (((t / 400u) + i) & 1u) ? rgb(255, 0, 0) : rgb(0, 200, 20);
        return;
    }
    unsigned lit = (uint32_t)days_left < n ? (unsigned)days_left : n;
    for (unsigned i = 0; i < lit; i++) o[i] = (i & 1u) ? rgb(0, 200, 20) : rgb(255, 0, 0);
    if ((uint32_t)days_left <= n) {                     /* the pixel that goes out next breathes */
        uint32_t x = t % 1600u, tri = x < 800u ? x * 255u / 800u : (1600u - x) * 255u / 800u;
        o[lit - 1u] = scale(rgb(255, 255, 255), 90u + ease(tri) * 165u / 255u);
    }
}

static void m_party(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    uint32_t step = t / 180u, p = t % 180u, fade = 255u - p * 85u / 180u;
    for (unsigned i = 0; i < c->count; i++)
        o[i] = scale(wheel(hash3(c->seed, i, step)), fade);
}

/* Colors that drift slowly, with a twinkle: neighbors share a color family (a third of the wheel is spread along
 * the string, plus a little of each pixel's own), the whole palette turns once in about 3 minutes, and 3 in 8
 * pixels sparkle brighter and a little whiter each cycle. A set color is ignored: the mode is about the drift. */
static void m_colors(const hl_cfg_t *c, uint32_t t, int32_t dl, hl_rgb_t *o)
{
    (void)dl;
    const uint32_t cyc = 2200u;
    unsigned n = c->count ? c->count : 1u;
    for (unsigned i = 0; i < c->count; i++) {
        uint32_t hue = t / 700u + (uint32_t)i * 85u / n + (hash3(c->seed, i, 5u) & 31u);
        hl_rgb_t col = wheel(hue);
        uint32_t u = t + hash3(c->seed, i, 77u) % cyc, slot = u / cyc, p = u % cyc;
        uint32_t h = hash3(c->seed, i, slot + 2000u);
        uint32_t env = 0;
        if ((h & 7u) < 3u) {
            uint32_t dur = 700u + (h >> 8) % 700u;
            if (p < dur) {
                uint32_t q = dur / 3u;
                env = p < q ? p * 255u / q : (dur - p) * 255u / (dur - q);
            }
        }
        uint32_t level = 110u + env * (255u - 110u) / 255u, w = env / 4u;      /* at the peak: a quarter of the way to white */
        col = rgb((uint8_t)(col.r + (255u - col.r) * w / 255u), (uint8_t)(col.g + (255u - col.g) * w / 255u),
                  (uint8_t)(col.b + (255u - col.b) * w / 255u));
        o[i] = scale(col, level);
    }
}

typedef void (*mode_fn)(const hl_cfg_t *, uint32_t, int32_t, hl_rgb_t *);
static const struct { const char *name; mode_fn fn; } modes[HL_MODE_N] = {
    { "warm", m_warm }, { "candy", m_candy }, { "twinkle", m_twinkle }, { "snow", m_snow }, { "chase", m_chase },
    { "rainbow", m_rainbow }, { "breathe", m_breathe }, { "candle", m_candle }, { "countdown", m_countdown },
    { "party", m_party }, { "colors", m_colors }, { "greenwhite", m_greenwhite }, { "bluewhite", m_bluewhite }, { "unicorn", m_unicorn }, { "flash", m_flash }, { "stripes", m_stripes }, { "fade", m_fade }, { "police", m_police },
    { "comet", m_comet }, { "redgreen", m_redgreen }, { "glow", m_glow }, { "starlight", m_starlight }, { "embers", m_embers },
    { "shimmer", m_shimmer }, { "northstar", m_northstar },
};

const char *hl_mode_name(unsigned mode) { return mode < HL_MODE_N ? modes[mode].name : "?"; }

void hl_mode_frame(const hl_cfg_t *cfg, uint32_t t_ms, int32_t days_left, hl_rgb_t *out)
{
    unsigned m = cfg->mode < HL_MODE_N ? cfg->mode : 0u;
    modes[m].fn(cfg, t_ms, days_left, out);
}

void hl_finish(const hl_cfg_t *cfg, const hl_rgb_t *in, hl_rgb_t *out)
{
    uint32_t e = umin(cfg->bright, cfg->cap);
    if (e > 100u) e = 100u;
    for (unsigned i = 0; i < cfg->count; i++) {
        out[i].r = (uint8_t)(hl_gamma_tab[in[i].r] * e / 100u);
        out[i].g = (uint8_t)(hl_gamma_tab[in[i].g] * e / 100u);
        out[i].b = (uint8_t)(hl_gamma_tab[in[i].b] * e / 100u);
    }
}

/* ---- calendar ----------------------------------------------------------------------------------------------- */

int32_t hl_days_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    int32_t era = (y >= 0 ? y : y - 399) / 400;
    uint32_t yoe = (uint32_t)(y - era * 400);
    uint32_t doy = (153u * (uint32_t)(m + (m > 2 ? -3 : 9)) + 2u) / 5u + (uint32_t)d - 1u;
    uint32_t doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097 + (int32_t)doe - 719468;
}

static int year_of_day(int32_t z)
{
    z += 719468;
    int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    uint32_t doe = (uint32_t)(z - era * 146097);
    uint32_t yoe = (doe - doe / 1460u + doe / 36524u - doe / 146096u) / 365u;
    int y = (int)yoe + era * 400;
    uint32_t doy = doe - (365u * yoe + yoe / 4u - yoe / 100u);
    uint32_t mp = (5u * doy + 2u) / 153u;
    uint32_t m = mp < 10u ? mp + 3u : mp - 9u;
    return y + (m <= 2u);
}

int32_t hl_days_until_xmas(int32_t day)
{
    int y = year_of_day(day);
    int32_t x = hl_days_from_civil(y, 12, 25);
    if (day > x) x = hl_days_from_civil(y + 1, 12, 25);
    return x - day;
}

/* ---- state -------------------------------------------------------------------------------------------------- */

void hl_init(hl_t *h, unsigned count)
{
    unsigned char *p = (unsigned char *)h;
    for (size_t i = 0; i < sizeof *h; i++) p[i] = 0;
    h->cfg.count = (uint16_t)(count < 1u ? 1u : count > HL_MAX_PIXELS ? HL_MAX_PIXELS : count);
    h->cfg.mode = HL_WARM;
    h->cfg.bright = 100;
    h->cfg.cap = HL_DEFAULT_CAP;
    h->cfg.speed = 100;
    h->cfg.seed = 12345u;
    h->cfg.order = HL_ORDER_GRB;
    h->cfg.on = 1;
    h->lit = 1;
}

void hl_set_time(hl_t *h, unsigned hour, unsigned minute)
{
    h->day_ms = ((hour % 24u) * 60u + minute % 60u) * 60000u;
    h->has_clock = 1;
}

static int dim(int y, int m)
{
    static const uint8_t d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0) ? 29 : d[m - 1];
}

int hl_set_date(hl_t *h, int year, int month, int day)
{
    if (year < 1970 || year > 2100 || month < 1 || month > 12 || day < 1 || day > dim(year, month)) return -1;
    h->day = hl_days_from_civil(year, month, day);
    h->cfg.has_date = 1;
    return 0;
}

void hl_render(hl_t *h, uint32_t now_ms)
{
    uint32_t dt = h->started ? now_ms - h->last_ms : 0u;
    h->started = 1;
    h->last_ms = now_ms;
    h->phase_ms += (uint32_t)((uint64_t)dt * h->cfg.speed / 100u);
    h->day_ms += dt;
    while (h->day_ms >= 86400000u) { h->day_ms -= 86400000u; h->day++; }

    const hl_cfg_t *c = &h->cfg;
    h->lit = 1;
    if (c->sched_on && h->has_clock) {
        uint32_t m = h->day_ms / 60000u;
        if (c->sched_start < c->sched_end) h->lit = m >= c->sched_start && m < c->sched_end;
        else if (c->sched_start > c->sched_end) h->lit = m >= c->sched_start || m < c->sched_end;
    }
    hl_rgb_t raw[HL_MAX_PIXELS];
#ifndef HL_NO_EXT
    h->ext_live = h->ext_live && (uint32_t)(now_ms - h->ext_ms) < HL_EXT_HOLD_MS;
#endif
    if (h->lit && c->on) {
#ifndef HL_NO_EXT
        if (h->ext_live) {
            for (unsigned i = 0; i < c->count; i++) raw[i] = rgb(h->ext[i * 3u], h->ext[i * 3u + 1u], h->ext[i * 3u + 2u]);
        } else
#endif
        hl_mode_frame(c, h->phase_ms, c->has_date ? hl_days_until_xmas(h->day) : -1, raw);
        hl_finish(c, raw, h->px);
    } else {
        for (unsigned i = 0; i < c->count; i++) h->px[i] = rgb(0, 0, 0);
    }
    h->frame_ma = hl_frame_current_ma(h->px, c->count);
}

uint32_t hl_frame_current_ma(const hl_rgb_t *px, unsigned count)
{
    uint32_t sum = 0;
    for (unsigned i = 0; i < count; i++) sum += (uint32_t)px[i].r + px[i].g + px[i].b;
    return (sum * HL_MA_PER_PIXEL + 382u) / 765u;
}

uint32_t hl_current_ma(const hl_t *h) { return h->frame_ma; }

#ifndef HL_NO_EXT
void hl_ext_write(hl_t *h, uint32_t offset, const uint8_t *data, uint32_t len, uint32_t now_ms)
{
    uint32_t cap = (uint32_t)h->cfg.count * 3u;
    for (uint32_t i = 0; i < len && offset + i < cap; i++) h->ext[offset + i] = data[i];
    if (!h->ext_live) {                                /* a new push starts from black, not from stale bytes */
        for (uint32_t i = 0; i < cap; i++) if (i < offset || i >= offset + len) h->ext[i] = 0;
    }
    h->ext_live = 1;
    h->ext_ms = now_ms;
}
#endif

/* ---- command line ------------------------------------------------------------------------------------------- */

typedef struct { char *p; size_t left; } out_t;

static void put_s(out_t *o, const char *s)
{
    while (*s && o->left > 1) { *o->p++ = *s++; o->left--; }
}

static void put_u(out_t *o, uint32_t v)
{
    char tmp[11]; int n = 0;
    do { tmp[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n && o->left > 1) { *o->p++ = tmp[--n]; o->left--; }
}

static void put_2(out_t *o, uint32_t v) { if (v < 10u) put_s(o, "0"); put_u(o, v); }

static void put_hex(out_t *o, hl_rgb_t c)
{
    static const char hx[] = "0123456789abcdef";
    char s[7] = { hx[c.r >> 4], hx[c.r & 15], hx[c.g >> 4], hx[c.g & 15], hx[c.b >> 4], hx[c.b & 15], 0 };
    put_s(o, s);
}

static int lc(int ch) { return ch >= 'A' && ch <= 'Z' ? ch + 32 : ch; }

static const char *skip(const char *s) { while (*s == ' ' || *s == '\t') s++; return s; }

/* Match a word at s (case-insensitive) that ends at a space or the end of the line; advances *sp past it. */
static int word(const char **sp, const char *w)
{
    const char *s = skip(*sp);
    while (*w) { if (lc(*s) != *w) return 0; s++; w++; }
    if (*s && *s != ' ' && *s != '\t' && *s != '\r' && *s != '\n') return 0;
    *sp = s;
    return 1;
}

static int num(const char **sp, uint32_t *v)
{
    const char *s = skip(*sp);
    if (*s < '0' || *s > '9') return 0;
    uint32_t x = 0;
    while (*s >= '0' && *s <= '9') { x = x * 10u + (uint32_t)(*s - '0'); if (x > 100000000u) return 0; s++; }
    *sp = s; *v = x;
    return 1;
}

static int hexv(int ch) { return ch >= '0' && ch <= '9' ? ch - '0' : lc(ch) >= 'a' && lc(ch) <= 'f' ? lc(ch) - 'a' + 10 : -1; }

static int eol(const char *s) { s = skip(s); return *s == 0 || *s == '\r' || *s == '\n'; }

static int hhmm(const char **sp, uint32_t *hh, uint32_t *mm)
{
    const char *s = skip(*sp);
    if (!num(&s, hh) || *s != ':') return 0;
    s++;
    if (!num(&s, mm) || *hh > 23u || *mm > 59u) return 0;
    *sp = s;
    return 1;
}

static void status(const hl_t *h, out_t *o)
{
    const hl_cfg_t *c = &h->cfg;
    static const char *const ord[] = { "grb", "rgb", "brg", "rbg", "gbr", "bgr" };
    put_s(o, c->on ? "on " : "off "); put_s(o, "mode="); put_s(o, hl_mode_name(c->mode));
    put_s(o, " bright="); put_u(o, c->bright);
    put_s(o, " cap="); put_u(o, c->cap);
    put_s(o, " count="); put_u(o, c->count);
    put_s(o, " speed="); put_u(o, c->speed);
    put_s(o, " color="); if (c->has_color) put_hex(o, c->color); else put_s(o, "off");
    put_s(o, " order="); put_s(o, ord[c->order < 6 ? c->order : 0]);
    put_s(o, " time="); if (h->has_clock) { uint32_t m = h->day_ms / 60000u; put_2(o, m / 60u); put_s(o, ":"); put_2(o, m % 60u); } else put_s(o, "unset");
    put_s(o, " sched="); if (c->sched_on) { put_2(o, c->sched_start / 60u); put_s(o, ":"); put_2(o, c->sched_start % 60u); put_s(o, "-"); put_2(o, c->sched_end / 60u); put_s(o, ":"); put_2(o, c->sched_end % 60u); } else put_s(o, "off");
    put_s(o, " date="); put_s(o, c->has_date ? "set" : "unset");
    put_s(o, " ma="); put_u(o, h->frame_ma);
    put_s(o, "\n");
}

int hl_command(hl_t *h, const char *line, char *reply, size_t cap)
{
    out_t o = { reply, cap };
    hl_cfg_t *c = &h->cfg;
    const char *s = line;
    uint32_t a, b;
    int rc = 0;

    if (cap == 0) return -1;
    reply[0] = 0;                                       /* a reply is always a terminated string */
    if (eol(s)) { put_s(&o, "err: empty line, try help\n"); rc = -1; }
    else if (word(&s, "mode")) {
        int found = -1;
        if (num(&s, &a)) { if (a < HL_MODE_N) found = (int)a; }
        else {
            for (unsigned m = 0; m < HL_MODE_N && found < 0; m++) {
                const char *t = s;
                if (word(&t, modes[m].name)) { found = (int)m; s = t; }
            }
        }
        if (found < 0 || !eol(s)) { put_s(&o, "err: mode needs a name (see modes) or 0 to 10\n"); rc = -1; }
        else { c->mode = (uint8_t)found; put_s(&o, "ok mode="); put_s(&o, hl_mode_name((unsigned)found)); put_s(&o, "\n"); }
    }
    else if (word(&s, "next") || word(&s, "prev")) {
        int fwd = lc(skip(line)[0]) == 'n';
        c->mode = (uint8_t)(fwd ? (c->mode + 1u) % HL_MODE_N : (c->mode + HL_MODE_N - 1u) % HL_MODE_N);
        if (c->mode == HL_COUNTDOWN && !c->has_date)    /* no date: countdown shows one blinking pixel, so step over it */
            c->mode = (uint8_t)(fwd ? (c->mode + 1u) % HL_MODE_N : (c->mode + HL_MODE_N - 1u) % HL_MODE_N);
        put_s(&o, "ok mode="); put_s(&o, hl_mode_name(c->mode)); put_s(&o, "\n");
    }
    else if (word(&s, "bright")) {
        if (!num(&s, &a) || a > 100u || !eol(s)) { put_s(&o, "err: bright is 0 to 100\n"); rc = -1; }
        else {
            c->bright = (uint8_t)a; put_s(&o, "ok bright="); put_u(&o, a);
            if (a > c->cap) { put_s(&o, " (cap is "); put_u(&o, c->cap); put_s(&o, ", so it shows "); put_u(&o, c->cap); put_s(&o, ")"); }
            put_s(&o, "\n");
        }
    }
    else if (word(&s, "cap")) {
        if (!num(&s, &a) || a > 100u || !eol(s)) { put_s(&o, "err: cap is 0 to 100\n"); rc = -1; }
        else { c->cap = (uint8_t)a; put_s(&o, "ok cap="); put_u(&o, a); put_s(&o, "\n"); }
    }
    else if (word(&s, "pal")) {
        hl_rgb_t p[4]; unsigned n = 0; int ok = 1;
        for (;;) {
            s = skip(s);
            if (eol(s)) break;
            if (n == 4u) { ok = 0; break; }
            if (*s == '#') s++;
            int v[6];
            for (int i = 0; i < 6; i++) { v[i] = hexv(s[i] ? s[i] : 'x'); if (v[i] < 0) { ok = 0; break; } }
            if (!ok || (s[6] && s[6] != ' ' && s[6] != '\t' && s[6] != '\r' && s[6] != '\n')) { ok = 0; break; }
            p[n++] = rgb((uint8_t)(v[0] * 16 + v[1]), (uint8_t)(v[2] * 16 + v[3]), (uint8_t)(v[4] * 16 + v[5]));
            s += 6;
        }
        if (!ok || n == 0u) { put_s(&o, "err: pal is 1 to 4 colors, six hex digits each, like pal ff0000 ffffff\n"); rc = -1; }
        else {
            c->npal = (uint8_t)n; for (unsigned k = 0; k < n; k++) c->pal[k] = p[k];
            put_s(&o, "ok pal="); for (unsigned k = 0; k < n; k++) { if (k) put_s(&o, ","); put_hex(&o, p[k]); } put_s(&o, "\n");
        }
    }
    else if (word(&s, "color")) {
        if (word(&s, "off") && eol(s)) { c->has_color = 0; put_s(&o, "ok color=off\n"); }
        else {
            s = skip(s);
            if (*s == '#') s++;
            int v[6], ok = 1;
            for (int i = 0; i < 6; i++) { v[i] = hexv(s[i] ? s[i] : 'x'); if (v[i] < 0) { ok = 0; break; } }
            if (ok && !eol(s + 6)) ok = 0;
            if (!ok) { put_s(&o, "err: color is six hex digits, like ff8000, or off\n"); rc = -1; }
            else {
                c->color = rgb((uint8_t)(v[0] * 16 + v[1]), (uint8_t)(v[2] * 16 + v[3]), (uint8_t)(v[4] * 16 + v[5]));
                c->has_color = 1; put_s(&o, "ok color="); put_hex(&o, c->color); put_s(&o, "\n");
            }
        }
    }
    else if (word(&s, "count")) {
        if (!num(&s, &a) || a < 1u || a > HL_MAX_PIXELS || !eol(s)) { put_s(&o, "err: count is 1 to "); put_u(&o, HL_MAX_PIXELS); put_s(&o, "\n"); rc = -1; }
        else { c->count = (uint16_t)a; put_s(&o, "ok count="); put_u(&o, a); put_s(&o, "\n"); }
    }
    else if (word(&s, "speed")) {
        if (!num(&s, &a) || a < 10u || a > 400u || !eol(s)) { put_s(&o, "err: speed is 10 to 400\n"); rc = -1; }
        else { c->speed = (uint16_t)a; put_s(&o, "ok speed="); put_u(&o, a); put_s(&o, "\n"); }
    }
    else if (word(&s, "seed")) {
        if (!num(&s, &a) || !eol(s)) { put_s(&o, "err: seed is a number\n"); rc = -1; }
        else { c->seed = a; put_s(&o, "ok seed="); put_u(&o, a); put_s(&o, "\n"); }
    }
    else if (word(&s, "order")) {
        static const char *const ord[] = { "grb", "rgb", "brg", "rbg", "gbr", "bgr" };
        int f = -1;
        for (int i = 0; i < 6 && f < 0; i++) { const char *t = s; if (word(&t, ord[i])) { f = i; s = t; } }
        if (f < 0 || !eol(s)) { put_s(&o, "err: order is grb, rgb, brg, rbg, gbr or bgr\n"); rc = -1; }
        else { c->order = (uint8_t)f; put_s(&o, "ok order="); put_s(&o, ord[f]); put_s(&o, "\n"); }
    }
    else if (word(&s, "date")) {
        uint32_t y, m, d;
        const char *t = s;
        if (!num(&t, &y) || *t != '-') goto bad_date;
        t++;
        if (!num(&t, &m) || *t != '-') goto bad_date;
        t++;
        if (!num(&t, &d) || !eol(t) || hl_set_date(h, (int)y, (int)m, (int)d) != 0) goto bad_date;
        put_s(&o, "ok date set, days to Dec 25: "); put_u(&o, (uint32_t)hl_days_until_xmas(h->day)); put_s(&o, "\n");
        goto done;                                      /* falls to the terminator below */
    bad_date:
        put_s(&o, "err: date is yyyy-mm-dd\n"); rc = -1;
    }
    else if (word(&s, "time")) {
        if (!hhmm(&s, &a, &b) || !eol(s)) { put_s(&o, "err: time is hh:mm\n"); rc = -1; }
        else { hl_set_time(h, a, b); put_s(&o, "ok time="); put_2(&o, a); put_s(&o, ":"); put_2(&o, b); put_s(&o, "\n"); }
    }
    else if (word(&s, "sched")) {
        uint32_t a2, b2;
        if (word(&s, "off") && eol(s)) { c->sched_on = 0; put_s(&o, "ok sched=off\n"); }
        else if (!hhmm(&s, &a, &b) || !hhmm(&s, &a2, &b2) || !eol(s)) { put_s(&o, "err: sched is hh:mm hh:mm (on, off) or off\n"); rc = -1; }
        else {
            c->sched_on = 1; c->sched_start = (uint16_t)(a * 60u + b); c->sched_end = (uint16_t)(a2 * 60u + b2);
            put_s(&o, "ok sched on");
            if (!h->has_clock) put_s(&o, " (set the clock with time hh:mm, the schedule waits for it)");
            put_s(&o, "\n");
        }
    }
    else if (word(&s, "on") && eol(s)) { c->on = 1; put_s(&o, "ok on\n"); }
    else if (word(&s, "off") && eol(s)) { c->on = 0; put_s(&o, "ok off\n"); }
    else if (word(&s, "status")) status(h, &o);
    else if (word(&s, "modes")) {
        for (unsigned m = 0; m < HL_MODE_N; m++) { put_u(&o, m); put_s(&o, "="); put_s(&o, modes[m].name); put_s(&o, m + 1u < HL_MODE_N ? " " : "\n"); }
    }
    else if (word(&s, "help")) put_s(&o, "mode <name|0-24> next prev bright <0-100> cap <0-100> color <rrggbb|off> pal <rrggbb> [up to 4] count <n> speed <10-400> seed <n> order <grb|rgb|..> date <yyyy-mm-dd> time <hh:mm> sched <hh:mm> <hh:mm>|off status modes\n");
    else { put_s(&o, "err: unknown command, try help\n"); rc = -1; }
done:
    *o.p = 0;
    return rc;
}

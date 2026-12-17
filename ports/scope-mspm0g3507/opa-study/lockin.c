/* SPDX-License-Identifier: BSD-3-Clause
 * lockin: see lockin.h. Plain C99, integers only. */
#include "lockin.h"

/* sin(pi/2 * i/256) * 32767, i = 0..256, plus one repeated entry so the interpolation at i = 256 reads in range. */
static const int16_t qtab[258] = {
    0, 201, 402, 603, 804, 1005, 1206, 1407, 1608, 1809, 2009, 2210,
    2410, 2611, 2811, 3012, 3212, 3412, 3612, 3811, 4011, 4210, 4410, 4609,
    4808, 5007, 5205, 5404, 5602, 5800, 5998, 6195, 6393, 6590, 6786, 6983,
    7179, 7375, 7571, 7767, 7962, 8157, 8351, 8545, 8739, 8933, 9126, 9319,
    9512, 9704, 9896, 10087, 10278, 10469, 10659, 10849, 11039, 11228, 11417, 11605,
    11793, 11980, 12167, 12353, 12539, 12725, 12910, 13094, 13279, 13462, 13645, 13828,
    14010, 14191, 14372, 14553, 14732, 14912, 15090, 15269, 15446, 15623, 15800, 15976,
    16151, 16325, 16499, 16673, 16846, 17018, 17189, 17360, 17530, 17700, 17869, 18037,
    18204, 18371, 18537, 18703, 18868, 19032, 19195, 19357, 19519, 19680, 19841, 20000,
    20159, 20317, 20475, 20631, 20787, 20942, 21096, 21250, 21403, 21554, 21705, 21856,
    22005, 22154, 22301, 22448, 22594, 22739, 22884, 23027, 23170, 23311, 23452, 23592,
    23731, 23870, 24007, 24143, 24279, 24413, 24547, 24680, 24811, 24942, 25072, 25201,
    25329, 25456, 25582, 25708, 25832, 25955, 26077, 26198, 26319, 26438, 26556, 26674,
    26790, 26905, 27019, 27133, 27245, 27356, 27466, 27575, 27683, 27790, 27896, 28001,
    28105, 28208, 28310, 28411, 28510, 28609, 28706, 28803, 28898, 28992, 29085, 29177,
    29268, 29358, 29447, 29534, 29621, 29706, 29791, 29874, 29956, 30037, 30117, 30195,
    30273, 30349, 30424, 30498, 30571, 30643, 30714, 30783, 30852, 30919, 30985, 31050,
    31113, 31176, 31237, 31297, 31356, 31414, 31470, 31526, 31580, 31633, 31685, 31736,
    31785, 31833, 31880, 31926, 31971, 32014, 32057, 32098, 32137, 32176, 32213, 32250,
    32285, 32318, 32351, 32382, 32412, 32441, 32469, 32495, 32521, 32545, 32567, 32589,
    32609, 32628, 32646, 32663, 32678, 32692, 32705, 32717, 32728, 32737, 32745, 32752,
    32757, 32761, 32765, 32766, 32767, 32767,
};

/* atan(2^-i) in turns * 2^32, i = 0..23 */
static const int32_t atan_tab[24] = { 536870912, 316933406, 167458907, 85004756, 42667331, 21354465, 10679838, 5340245, 2670163, 1335087, 667544, 333772, 166886, 83443, 41722, 20861, 10430, 5215, 2608, 1304, 652, 326, 163, 81 };

int32_t lockin_sin(uint32_t phase)
{
    uint32_t p = phase & 0x3FFFFFFFu;
    if (phase & 0x40000000u) p = 0x40000000u - p;           /* mirror the second and fourth quadrant */
    uint32_t i = p >> 22;                                    /* 0..256 */
    int32_t frac = (int32_t)((p >> 6) & 0xFFFFu);            /* 16 bits between entries */
    int32_t v = qtab[i] + ((((int32_t)qtab[i + 1] - qtab[i]) * frac + 0x8000) >> 16);
    return (phase & 0x80000000u) ? -v : v;
}

int32_t lockin_cos(uint32_t phase) { return lockin_sin(phase + 0x40000000u); }

uint32_t lockin_step_from_cycles(uint32_t k, uint32_t n)
{
    return (uint32_t)((((uint64_t)k << 32) + n / 2u) / n);
}

int lockin_whole_cycles(uint32_t step, uint32_t n)
{
    int32_t r = (int32_t)(step * n);   /* distance from a whole number of turns, in 2^-32 turn, wraps on purpose */
    if (r < 0) r = -r;
    return (uint32_t)r <= n;
}

void lockin_start(lockin_t *l, uint32_t step, uint32_t n_target, uint32_t phase0)
{
    l->step = step; l->n_target = n_target; l->phase = phase0; l->n = 0;
    l->sxc = l->sxs = l->sxx = 0; l->sx = l->sc = l->ss = 0;
}

int lockin_push(lockin_t *l, int16_t x)
{
    if (l->n >= l->n_target) return 1;
    int32_t c = lockin_cos(l->phase), s = lockin_sin(l->phase);
    int32_t xi = x;
    l->sxc += xi * c;
    l->sxs += xi * s;
    l->sxx += (int64_t)(xi * xi);
    l->sx += xi; l->sc += c; l->ss += s;
    l->phase += l->step;
    l->n++;
    return l->n >= l->n_target;
}

/* Vectoring CORDIC on (x, y) with x, y below 2^29 in magnitude. Returns the angle in turns * 2^32 (wrapping) and leaves
 * the length times 1.6467602 in *len. 24 iterations. */
static int32_t cordic(int32_t x, int32_t y, int32_t *len)
{
    int32_t ang = 0;
    if (x < 0) {                     /* bring the vector into the right half plane with a quarter-turn */
        int32_t t = x;
        if (y >= 0) { x = y; y = -t; ang = 0x40000000; }
        else        { x = -y; y = t; ang = -0x40000000; }
    }
    for (int i = 0; i < 24; i++) {
        int32_t xs = x >> i, ys = y >> i;
        if (y >= 0) { x += ys; y -= xs; ang += atan_tab[i]; }
        else        { x -= ys; y += xs; ang -= atan_tab[i]; }
    }
    *len = x;
    return ang;
}

void lockin_result(const lockin_t *l, lockin_result_t *r)
{
    int64_t n = (int64_t)l->n_target;
    /* mean removal: I = sum(x c) - sum(x) sum(c) / N */
    int64_t I = l->sxc - ((int64_t)l->sx * l->sc) / n;
    int64_t Q = -(l->sxs - ((int64_t)l->sx * l->ss) / n);
    /* counts*256: A = 2*hypot/N/32768, times 256 -> hypot / (N * 64) */
    int64_t d = n * 64;
    r->i_q8 = (int32_t)(I / d);
    r->q_q8 = (int32_t)(Q / d);
    /* length and angle: scale down so the CORDIC stays inside 32 bits, keep the shift for the length */
    int64_t m = (I < 0 ? -I : I) > (Q < 0 ? -Q : Q) ? (I < 0 ? -I : I) : (Q < 0 ? -Q : Q);
    int sh = 0;
    while ((m >> sh) >= ((int64_t)1 << 28)) sh++;
    int32_t len;
    r->phase_q32 = cordic((int32_t)(I >> sh), (int32_t)(Q >> sh), &len);
    int64_t h = ((int64_t)len * 39797) >> 16;     /* times 0.6072529 (CORDIC gain) */
    r->mag_q8 = (uint32_t)(((h << sh)) / d);
    r->dc_q8 = (int32_t)(((int64_t)l->sx * 256) / n);
    /* variance = sum(x^2)/N - mean^2, counts^2 * 256 */
    int64_t v = (l->sxx * 256) / n - ((((int64_t)l->sx * l->sx) / n) * 256) / n;
    r->var_q8 = (uint32_t)(v < 0 ? 0 : v);
}

int32_t lockin_phase_mdeg(int32_t phase_q32)
{
    return (int32_t)(((int64_t)phase_q32 * 360000) >> 32);
}

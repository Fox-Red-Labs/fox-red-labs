#include <string.h>
#include "dd_gate_samples.h"
static uint32_t isq(uint64_t v) { uint64_t r = 0, b = 1ull << 62; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return (uint32_t)r; }
static int32_t ab(int32_t v) { return v < 0 ? -v : v; }
void ddg_init(ddg_t *g, uint16_t height_x10) {
    dd_params_t p = { height_x10, 0 };
    memset(g, 0, sizeof *g); dd_init(&g->core, &p);
}
int ddg_sample(ddg_t *g, uint32_t t_ms, int32_t x, int32_t y, int32_t z) {
    int32_t v[3] = { x, y, z }; int k, added = 0; dd_event_t e;
    if (!g->cal_done) {
        for (k = 0; k < 3; k++) g->sum[k] += v[k];
        if (++g->n == DDG_CAL_N) {
            int64_t m2 = 0;
            for (k = 0; k < 3; k++) { int32_t s = g->sum[k]; g->rest_mean[k] = (s >= 0 ? s + (int32_t)DDG_CAL_N / 2 : s - (int32_t)DDG_CAL_N / 2) / (int32_t)DDG_CAL_N; g->off[k] = g->rest_mean[k]; m2 += (int64_t)g->rest_mean[k] * g->rest_mean[k]; }
            g->off[2] -= 1000;                      /* flat, LCD up: Z carries +1 g */
            g->rest_mag_mg = isq((uint64_t)m2);     /* length of the rest vector with the nominal zero-g: 1000 mg if sensitivity and offsets are on the data sheet */
            g->cal_done = 1;
        }
        return 0;
    }
    int32_t a[3], mx = 0, inband = 1;
    for (k = 0; k < 3; k++) { a[k] = v[k] - g->off[k]; if (ab(a[k]) > mx) mx = ab(a[k]); if (ab(a[k]) >= DDG_FF_MG) inband = 0; }
    if (inband) { if (g->ff_run < 255) g->ff_run++; if (g->ff_run == DDG_FF_SAMPLES) dd_on_freefall(&g->core, t_ms); }
    else g->ff_run = 0;
    if (mx >= DDG_IMPACT_MG && (g->last_impact_ms == 0 || t_ms - g->last_impact_ms >= DDG_HOLDOFF_MS)) {
        g->last_impact_ms = t_ms ? t_ms : 1u;
        dd_on_impact(&g->core, t_ms, (uint16_t)((mx + 999) / 1000));
    }
    dd_poll(&g->core, t_ms);
    while (dd_take_event(&g->core, &e)) {
        if (g->n_ev < DDG_MAX_EV) { ddg_ev_t *o = &g->ev[g->n_ev++]; o->t_ms = t_ms; o->cls = (uint8_t)((e.flags >> 4) & 3u); o->freefall_ms = e.freefall_ms; o->peak_g = e.peak_g; o->event_id = e.event_id; o->drop_count = e.drop_count; o->confidence = e.confidence; added++; }
    }
    return added;
}

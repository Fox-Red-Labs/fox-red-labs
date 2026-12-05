#include <math.h>
#include "approach.h"

void approach_init(Approach *a)
{
    a->near = 0; a->hist = 0; a->started = 0; a->last_frame = 0; a->last_hold_frame = 0; a->range_m = 0.f;
}

static uint32_t popcount8(uint8_t v) { uint32_t c = 0; while (v) { c += v & 1u; v >>= 1; } return c; }

int approach_step(Approach *a, uint32_t frame, const ApproachPoint *p, uint32_t n, int *changed)
{
    int was = a->near, hit = 0, hold = 0;
    float hit_r = 1e9f, hold_r = 1e9f;
    for (uint32_t i = 0; i < n; i++) {
        if (!isfinite(p[i].x) || !isfinite(p[i].y) || !isfinite(p[i].v)) { continue; }
        float r = sqrtf(p[i].x * p[i].x + p[i].y * p[i].y);
        if (r <= APPROACH_HOLD_M) { hold = 1; if (r < hold_r) { hold_r = r; } }
        int toward = p[i].v <= -APPROACH_TOWARD_MPS;
        if ((r <= APPROACH_NEAR_M && toward) || r <= APPROACH_CLOSE_M) { hit = 1; if (r < hit_r) { hit_r = r; } }
    }
    const uint8_t mask = (uint8_t)((1u << APPROACH_WINDOW_FRAMES) - 1u);
    if (!a->started) { a->started = 1; a->last_hold_frame = frame; a->last_frame = frame - 1u; }
    /* frames that never arrived count as frames without a hit */
    for (uint32_t gap = frame - a->last_frame; gap > 1u && gap <= 8u; gap--) { a->hist = (uint8_t)((a->hist << 1) & mask); }
    if (frame - a->last_frame > 8u) { a->hist = 0; }
    a->last_frame = frame;
    a->hist = (uint8_t)(((a->hist << 1) | (hit ? 1u : 0u)) & mask);
    if (hold) { a->last_hold_frame = frame; }

    if (!a->near) {
        if (popcount8(a->hist) >= APPROACH_HIT_FRAMES) { a->near = 1; a->range_m = hit ? hit_r : hold_r; }
    } else {
        if (hold) { a->range_m = hold_r; }
        if ((uint32_t)(frame - a->last_hold_frame) >= APPROACH_RELEASE_FRAMES) { a->near = 0; a->hist = 0; }
    }
    if (changed) { *changed = (a->near != was); }
    return a->near;
}

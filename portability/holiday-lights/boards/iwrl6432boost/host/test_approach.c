/* Host test of approach.c. Frames are 100 ms. Doppler is negative toward the radar. */
#include <stdio.h>
#include <math.h>
#include "../approach.h"

static int checks, failed;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static Approach A; static uint32_t fr;
static int step(const ApproachPoint *p, uint32_t n) { int ch; return approach_step(&A, fr++, p, n, &ch); }
static int step_ch(const ApproachPoint *p, uint32_t n, int *ch) { return approach_step(&A, fr++, p, n, ch); }
static void fresh(void) { approach_init(&A); fr = 1000; }
/* a point straight ahead at range r with radial speed v */
static ApproachPoint pt(float r, float v) { ApproachPoint p = { 0.f, r, 0.f, v }; return p; }
static int empty(uint32_t k) { int s = 0; for (uint32_t i = 0; i < k; i++) { s = step(0, 0); } return s; }

int main(void)
{
    /* walk-up: 6 m to 1 m at 1.3 m/s (0.13 m a frame), Doppler -1.34 */
    fresh();
    int first_on = -1; float r = 6.f;
    for (int i = 0; i < 50 && r > 1.f; i++, r -= 0.13f) {
        ApproachPoint p = pt(r, -1.34f);
        int s = step(&p, 1);
        if (s && first_on < 0) { first_on = i; CHECK(r <= APPROACH_NEAR_M); CHECK(A.range_m > 3.5f && A.range_m <= APPROACH_NEAR_M); }
        if (r > APPROACH_NEAR_M + 0.01f) { CHECK(s == 0); }
    }
    CHECK(first_on >= 0);
    CHECK(A.near == 1);
    /* the third hit raises it: 4.0 m is reached at i = 16, so on at i = 18 */
    CHECK(first_on >= 16 && first_on <= 18);

    /* walk-away from 3 m out to 8 m (Doppler positive): never near, since r > 2 m and not toward */
    fresh();
    r = 3.f;
    for (int i = 0; i < 50; i++, r += 0.13f) { ApproachPoint p = pt(r, 1.34f); CHECK(step(&p, 1) == 0); }
    /* ... but someone leaving from inside 2 m counts at any speed, so it comes on */
    fresh();
    r = 1.5f; int on = 0;
    for (int i = 0; i < 4; i++, r += 0.13f) { ApproachPoint p = pt(r, 1.34f); on = step(&p, 1); }
    CHECK(on == 1);

    /* a person passing sideways far out: 6 m ahead, crossing, radial speed about 0 (and a little either way) */
    fresh();
    for (int i = 0; i < 60; i++) { ApproachPoint p = pt(6.f, (i & 1) ? -0.67f : 0.67f); CHECK(step(&p, 1) == 0); }
    CHECK(A.near == 0);
    /* sideways at 3 m, radial speed below the toward threshold: not a hit */
    fresh();
    for (int i = 0; i < 40; i++) { ApproachPoint p = { 3.f, 0.5f, 0.f, -0.3f }; CHECK(step(&p, 1) == 0); }
    /* sideways at 3 m with a toward Doppler bin (one bin, 0.67): that is a hit, and it comes on */
    fresh();
    for (int i = 0; i < 5; i++) { ApproachPoint p = { 3.f, 0.5f, 0.f, -0.67f }; step(&p, 1); }
    CHECK(A.near == 1);

    /* noise frames: one stray point inside 2 m, then empties: 1 of 5 */
    fresh();
    { ApproachPoint p = pt(1.5f, 0.f); step(&p, 1); }
    CHECK(A.near == 0); empty(10); CHECK(A.near == 0);
    /* two hits in five frames are not enough */
    fresh();
    { ApproachPoint p = pt(1.5f, 0.f); step(&p, 1); step(0, 0); step(&p, 1); step(0, 0); step(0, 0); }
    CHECK(A.near == 0);
    /* three of five are enough, in any order */
    fresh();
    { ApproachPoint p = pt(1.5f, 0.f); step(&p, 1); step(0, 0); step(&p, 1); step(0, 0); step(&p, 1); }
    CHECK(A.near == 1);
    /* three hits spread over six frames fall out of the window */
    fresh();
    { ApproachPoint p = pt(1.5f, 0.f); step(&p, 1); empty(4); step(&p, 1); step(&p, 1); }
    CHECK(A.near == 0);
    /* junk points: NaN and far points do nothing */
    fresh();
    for (int i = 0; i < 20; i++) { ApproachPoint p[2] = { { NAN, 1.f, 0.f, -1.f }, pt(12.f, -2.f) }; step(p, 2); }
    CHECK(A.near == 0);
    /* many points in a frame count as one hit: a single frame cannot raise it */
    fresh();
    { ApproachPoint p[6]; for (int i = 0; i < 6; i++) { p[i] = pt(1.5f + 0.1f * i, -1.f); } step(p, 6); }
    CHECK(A.near == 0);
    /* a frame gap counts as empty frames: hit, gap of 4 missing frames, hit, hit is 3 hits but the first fell out */
    fresh();
    { ApproachPoint p = pt(1.5f, 0.f); step(&p, 1); fr += 4; step(&p, 1); step(&p, 1); }
    CHECK(A.near == 0);

    /* hold and release: come on, then empty frames; stays on through 29 and drops on the 30th (3.0 s) */
    fresh();
    { ApproachPoint p = pt(1.5f, -1.f); step(&p, 1); step(&p, 1); step(&p, 1); }
    CHECK(A.near == 1);
    int s = 1, ch = 0, drop_at = -1;
    for (int i = 1; i <= 40; i++) { s = step_ch(0, 0, &ch); if (!s && drop_at < 0) { drop_at = i; CHECK(ch == 1); } }
    CHECK(APPROACH_RELEASE_FRAMES == 30u);
    CHECK(drop_at == 30);
    CHECK(A.near == 0);
    /* a point at 4.9 m (inside 5.0, no hit) keeps it on; one at 5.1 m does not */
    fresh();
    { ApproachPoint p = pt(1.5f, -1.f); step(&p, 1); step(&p, 1); step(&p, 1); }
    for (int i = 0; i < 100; i++) { ApproachPoint p = pt(4.9f, 0.f); step(&p, 1); }
    CHECK(A.near == 1);
    for (int i = 0; i < 29; i++) { ApproachPoint p = pt(5.1f, 0.f); step(&p, 1); }
    CHECK(A.near == 1);
    { ApproachPoint p = pt(5.1f, 0.f); step(&p, 1); }
    CHECK(A.near == 0);
    /* a point inside 5 m again at frame 29 of the wait restarts the 3 s */
    fresh();
    { ApproachPoint p = pt(1.5f, -1.f); step(&p, 1); step(&p, 1); step(&p, 1); }
    empty(29); CHECK(A.near == 1);
    { ApproachPoint p = pt(4.5f, 0.f); step(&p, 1); }
    empty(29); CHECK(A.near == 1);
    empty(1); CHECK(A.near == 0);
    /* after release it needs fresh hits: one point does not bring it back */
    { ApproachPoint p = pt(1.5f, 0.f); step(&p, 1); }
    CHECK(A.near == 0);
    /* change flag: set only on the two edges */
    fresh();
    { int edges = 0; ApproachPoint p = pt(1.5f, -1.f);
      for (int i = 0; i < 6; i++) { int c; approach_step(&A, fr++, &p, 1, &c); edges += c; }
      for (int i = 0; i < 40; i++) { int c; approach_step(&A, fr++, 0, 0, &c); edges += c; }
      CHECK(edges == 2); }

    printf("%d checks, %d failed\n", checks, failed);
    return failed != 0;
}

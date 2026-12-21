#include <math.h>
#include "foc.h"
#ifdef RAMFUNC_LOOP   /* flash build with the control step copied to RAM */
#pragma CODE_SECTION(foc_step, ".TI.ramfunc")
#pragma CODE_SECTION(pi_run, ".TI.ramfunc")
#endif

static float pi_run(pi_t *p, float err)
{
    float out = p->kp * err + p->integ + p->ki * err;
    if (out > p->hi) out = p->hi; else if (out < p->lo) out = p->lo;
    else p->integ += p->ki * err;          /* integrate only when not saturated */
    return out;
}

void foc_init(foc_t *f)
{
    pi_t p = { 0.5f, 0.01f, 0.0f, -1.0f, 1.0f };
    f->id = p; f->iq = p; f->id_ref = 0.0f; f->iq_ref = 0.3f;
    f->da = f->db = f->dc = 0.5f;
}

void foc_step(foc_t *f, float ia, float ib, float theta)
{
    const float inv_sqrt3 = 0.57735026919f;
    /* Clarke: three phases to two axes (ic = -ia - ib) */
    float al = ia, be = (ia + 2.0f * ib) * inv_sqrt3;
    /* Park: rotate into the rotor frame */
    float s = sinf(theta), c = cosf(theta);
    float d = al * c + be * s, q = be * c - al * s;
    /* Two PI current controllers */
    float vd = pi_run(&f->id, f->id_ref - d), vq = pi_run(&f->iq, f->iq_ref - q);
    /* Inverse Park */
    float va = vd * c - vq * s, vb = vd * s + vq * c;
    /* Space-vector PWM by min-max injection */
    float a = va, b = -0.5f * va + 0.8660254038f * vb, cc = -0.5f * va - 0.8660254038f * vb;
    float mx = a > b ? (a > cc ? a : cc) : (b > cc ? b : cc);
    float mn = a < b ? (a < cc ? a : cc) : (b < cc ? b : cc);
    float off = -0.5f * (mx + mn);
    f->da = 0.5f + 0.5f * (a + off); f->db = 0.5f + 0.5f * (b + off); f->dc = 0.5f + 0.5f * (cc + off);
}

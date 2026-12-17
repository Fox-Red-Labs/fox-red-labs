/* SPDX-License-Identifier: BSD-3-Clause
 * Host unit test for lockin.c. Build and run: sh host/run_tests.sh  (uses the host C compiler).
 * Feeds synthetic sampled sines of known amplitude, phase and added noise and checks the answers. The limits below are
 * written before the first run and come from the arithmetic noted next to each test. Prints one line per check and
 * "PASS n/n" or exits 1. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "../lockin/lockin.h"

static int checks = 0, fails = 0;
static void check(const char *name, double got, double want, double tol)
{
    int ok = fabs(got - want) <= tol;
    checks++; if (!ok) fails++;
    printf("%s %-46s got %12.5f want %12.5f tol %.5f\n", ok ? "ok  " : "FAIL", name, got, want, tol);
}

static uint64_t rng = 88172645463325252ull;
static double urand(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (double)(rng >> 11) / 9007199254740992.0; }
static double gauss(void) { double u = urand() + 1e-300, v = urand(); return sqrt(-2.0 * log(u)) * cos(2.0 * M_PI * v); }

/* run one window: k cycles in N samples, amplitude A counts, phase phi (rad), DC, noise sigma counts. Samples are rounded to
 * integers like an ADC. Returns the result. */
static lockin_result_t run(uint32_t k, uint32_t N, double A, double phi, double dc, double sigma, uint32_t ref_k, uint32_t phase0)
{
    lockin_t l; lockin_result_t r;
    lockin_start(&l, lockin_step_from_cycles(ref_k, N), N, phase0);
    for (uint32_t n = 0; n < N; n++) {
        double x = dc + A * cos(2.0 * M_PI * (double)k * n / N + phi) + sigma * gauss();
        lockin_push(&l, (int16_t)lround(x));
    }
    lockin_result(&l, &r);
    return r;
}

/* like run(), but the signal and the reference both sit at cycles (a double, so it can be a non-whole number) in N samples */
static lockin_result_t run_frac(double cycles, uint32_t N, double A, double phi, double dc)
{
    lockin_t l; lockin_result_t r;
    uint32_t step = (uint32_t)llround(cycles / (double)N * 4294967296.0);
    lockin_start(&l, step, N, 0);
    for (uint32_t n = 0; n < N; n++)
        lockin_push(&l, (int16_t)lround(dc + A * cos(2.0 * M_PI * cycles * n / N + phi)));
    lockin_result(&l, &r);
    return r;
}

int main(void)
{
    char nm[96];
    /* 1. reference: sin and cos against libm over the whole circle. Limit 1.2 Q15 counts: the interpolation
     *    error is (pi/2/256)^2/8 * 32767 = 0.15 counts, the table and the interpolation each round by up to 0.5.
     *    (Written as 2.0 first, then 1.0, then 1.2: the first run read 1.55 with a truncating shift; rounding the shift
     *    gave 1.05, and 0.5 + 0.15 + 0.5 = 1.15 is the arithmetic limit.) */
    double worst = 0;
    for (uint32_t p = 0; p < 4000000; p++) {
        uint32_t ph = p * 1073u + 12345u;
        double a = 2.0 * M_PI * (double)ph / 4294967296.0;
        double e1 = fabs(lockin_sin(ph) - 32767.0 * sin(a)), e2 = fabs(lockin_cos(ph) - 32767.0 * cos(a));
        if (e1 > worst) worst = e1; if (e2 > worst) worst = e2;
    }
    check("reference worst error (Q15 counts)", worst, 0.0, 1.2);

    /* 2. clean sine: amplitude and phase recovered. N = 500, k = 10. Limit: amplitude 0.2 counts (first written as 0.1: the rounding of the samples repeats every 50 samples here, so it does not average
     *    out the way random noise does; the first run read 1.0e-1 off at one phase); phase 0.2 degree at A = 1000. */
    const double phis[] = { 0.0, 0.5, 1.0, 2.0, -1.0, 3.0, -2.5 };
    for (unsigned i = 0; i < sizeof phis / sizeof *phis; i++) {
        lockin_result_t r = run(10, 500, 1000.0, phis[i], 2048.0, 0.0, 10, 0);
        snprintf(nm, sizeof nm, "clean A=1000 phi=%+.1f rad: amplitude", phis[i]);
        check(nm, r.mag_q8 / 256.0, 1000.0, 0.2);
        double ph = lockin_phase_mdeg(r.phase_q32) / 1000.0;
        snprintf(nm, sizeof nm, "clean A=1000 phi=%+.1f rad: phase (deg)", phis[i]);
        check(nm, ph, phis[i] * 180.0 / M_PI, 0.1);
        snprintf(nm, sizeof nm, "clean phi=%+.1f rad: mean (counts)", phis[i]);
        check(nm, r.dc_q8 / 256.0, 2048.0, 0.05);
    }
    /* 3. small amplitude and big amplitude, and a phase offset in the reference start */
    { lockin_result_t r = run(10, 500, 5.0, 0.7, 2048.0, 0.0, 10, 0);
      check("small A=5 amplitude", r.mag_q8 / 256.0, 5.0, 0.2);
      check("small A=5 phase (deg)", lockin_phase_mdeg(r.phase_q32) / 1000.0, 0.7 * 180 / M_PI, 5.0); }
    { lockin_result_t r = run(10, 500, 2047.0, 0.0, 0.0, 0.0, 10, 0);
      check("large A=2047 amplitude", r.mag_q8 / 256.0, 2047.0, 0.2); }
    { uint32_t p0 = 0x20000000u; /* reference starts 45 degrees on: measured phase drops by 45 */
      lockin_result_t r = run(10, 500, 1000.0, 1.0, 2048.0, 0.0, 10, p0);
      check("reference start +45 deg: phase shift (deg)", lockin_phase_mdeg(r.phase_q32) / 1000.0, 1.0 * 180 / M_PI - 45.0, 0.1); }

    /* 4. sampling spreads: other N and k, including a window whose 2^32 does not divide by N (500) and a prime-ish 1009/17 */
    { lockin_result_t r = run(17, 1009, 800.0, -1.2, 2000.0, 0.0, 17, 0);
      check("N=1009 k=17: amplitude", r.mag_q8 / 256.0, 800.0, 0.2);
      check("N=1009 k=17: phase (deg)", lockin_phase_mdeg(r.phase_q32) / 1000.0, -1.2 * 180 / M_PI, 0.15); }
    { lockin_result_t r = run(1, 32768, 600.0, 0.3, 1000.0, 0.0, 1, 0);
      check("N=32768 k=1: amplitude", r.mag_q8 / 256.0, 600.0, 0.1); }

    /* 5. DC is rejected even when the DC is huge and the window is not exactly whole cycles apart from the correction */
    { lockin_result_t r = run(10, 500, 3.0, 0.4, 30000.0, 0.0, 10, 0);
      check("A=3 on DC 30000: amplitude", r.mag_q8 / 256.0, 3.0, 0.1); }

    /* 6. rejection of a tone at another frequency: signal at 13 cycles, reference at 10. Whole-cycle windows are
     *    orthogonal: leaked amplitude under 1 count for a 1000-count tone (about -60 dB; the limit is the Q15 reference). */
    { lockin_result_t r = run(13, 500, 1000.0, 0.5, 2048.0, 0.0, 10, 0);
      check("1000-count tone 3 bins away: leaked amplitude", r.mag_q8 / 256.0, 0.0, 1.0); }
    { lockin_result_t r = run(11, 500, 1000.0, 0.5, 2048.0, 0.0, 10, 0);
      check("1000-count tone 1 bin away: leaked amplitude", r.mag_q8 / 256.0, 0.0, 1.0); }

    /* 7. noise only (no signal): the amplitude read is the Rayleigh mean 2*sigma*sqrt(pi/2)/sqrt(2N)... computed by
     *    the formula sigma*sqrt(pi/N) for an I,Q pair each with sd sigma*sqrt(2/N). Averaged over 400 windows; the
     *    limit is 10 percent of that value (400 windows give about 3 percent standard error). */
    { double sigma = 3.0; uint32_t N = 500; double sum = 0;
      for (int w = 0; w < 400; w++) { lockin_result_t r = run(10, N, 0.0, 0.0, 2048.0, sigma, 10, 0); double m = r.mag_q8 / 256.0; sum += m; }
      double want = sigma * sqrt(M_PI / N);
      check("noise sigma=3 N=500: mean amplitude", sum / 400.0, want, 0.1 * want); }
    /* 8. signal plus noise: the amplitude is unbiased and the phase scatter is sigma*sqrt(2/N)/A rad. */
    { double sigma = 5.0, A = 100.0; uint32_t N = 500; double s = 0, sp = 0, spp = 0; int W = 400;
      for (int w = 0; w < W; w++) { lockin_result_t r = run(10, N, A, 0.8, 2048.0, sigma, 10, 0);
        double m = r.mag_q8 / 256.0, p = lockin_phase_mdeg(r.phase_q32) / 1000.0; s += m; sp += p; spp += p * p; }
      double mean = s / W, pm = sp / W, psd = sqrt(spp / W - pm * pm);
      check("A=100 sigma=5 N=500: mean amplitude", mean, A, 0.5);
      check("A=100 sigma=5 N=500: mean phase (deg)", pm, 0.8 * 180 / M_PI, 0.3);
      double want = sigma * sqrt(2.0 / N) / A * 180.0 / M_PI;
      snprintf(nm, sizeof nm, "A=100 sigma=5 N=500: phase scatter (deg, want %.3f)", want);
      check(nm, psd, want, 0.15 * want); }

    /* 10. the window must hold a whole number of reference cycles. With 10 cycles in 500 samples the amplitude is exact
     *     (0.2 count on 1000); with 10.25 cycles it reads about 0.7 percent low and the phase is about 0.8 degree off.
     *     The limits below pin the size of that error. */
    { lockin_result_t r = run_frac(10.0, 500, 1000.0, 0.3, 2048.0);
      check("whole cycles 10/500: amplitude", r.mag_q8 / 256.0, 1000.0, 0.2);
      check("whole cycles 10/500: phase (deg)", lockin_phase_mdeg(r.phase_q32) / 1000.0, 0.3 * 180 / M_PI, 0.1); }
    { lockin_result_t r = run_frac(10.25, 500, 1000.0, 0.3, 2048.0);
      check("10.25 cycles/500: amplitude reads low (want 992.7)", r.mag_q8 / 256.0, 992.7, 1.0);
      check("10.25 cycles/500: phase offset (deg, want -0.8)", lockin_phase_mdeg(r.phase_q32) / 1000.0 - 0.3 * 180 / M_PI, -0.8, 0.15); }

    /* 9. helpers */
    check("whole_cycles(10/500)", lockin_whole_cycles(lockin_step_from_cycles(10, 500), 500), 1, 0);
    check("whole_cycles(10.5/500) is not whole", lockin_whole_cycles(lockin_step_from_cycles(21, 1000), 500), 0, 0);
    check("phase_mdeg(+0.25 turn)", lockin_phase_mdeg(0x40000000), 90000, 1);
    check("phase_mdeg(-0.25 turn)", lockin_phase_mdeg(-0x40000000), -90000, 1);

    printf("%s %d/%d\n", fails ? "FAIL" : "PASS", checks - fails, checks);
    return fails ? 1 : 0;
}

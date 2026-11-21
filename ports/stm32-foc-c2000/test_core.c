// Shared test of the portable FOC math (Clarke, Park, SVPWM, PI, second-order LPF, PLL, sliding-mode observer) from sirojudinMunir/stm32-FOC.
// Same source on the host and on the F2800137; each line goes through data(name, value) and the two outputs are compared by compare.py.
#include <math.h>
#include <stdint.h>
#include "FOC_math.h"
#include "pid_utils.h"
#include "lpf.h"
#include "pll.h"
#include "sliding_mode_observer.h"
void data(const char *name, long v);
static uint32_t rs = 1;
static float rnd(void) { rs = rs * 1664525UL + 1013904223UL; return (float)((rs >> 8) & 0xFFFFUL) / 65535.0f; }   // 0..1
static long q(float x) { return (long)(x * 1000.0f); }
void foc_core_test(void)
{
    int i; long sum; float maxerr, s, c, ia, ib, id, iq, ial, ibe, va, vb, vc;
    init_trig_lut();
    // 1. LUT sine against libm over 0..2pi in 512 steps
    maxerr = 0.0f; for (i = 0; i < 512; i++) { float th = TWO_PI * (float)i / 512.0f + 0.003f; float e = fast_sin(th) - sinf(th); if (e < 0) e = -e; if (e > maxerr) maxerr = e; }
    data("lut_sin_maxerr_x1e6", (long)(maxerr * 1000000.0f));
    // 2. Clarke then Park then inverse Park then inverse Clarke on 64 vectors: round trip error and a checksum
    sum = 0; maxerr = 0.0f; rs = 11;
    for (i = 0; i < 64; i++) {
        float th = rnd() * TWO_PI, e;
        ia = (rnd() - 0.5f) * 20.0f; ib = (rnd() - 0.5f) * 20.0f;
        pre_calc_sin_cos(th, &s, &c);
        clarke_transform(ia, ib, &ial, &ibe); park_transform(ial, ibe, s, c, &id, &iq);
        sum += q(id) + q(iq);
        inverse_park_transform(id, iq, s, c, &ial, &ibe); inverse_clarke_transform(ial, ibe, &va, &vb, &vc);
        e = va - ia; if (e < 0) e = -e; if (e > maxerr) maxerr = e;
        e = vb - ib; if (e < 0) e = -e; if (e > maxerr) maxerr = e;
    }
    data("clarke_park_checksum", sum); data("clarke_park_roundtrip_maxerr_x1e6", (long)(maxerr * 1000000.0f));
    // 3. SVPWM on 64 vectors inside the hexagon, 24 V bus, 3000-count period
    { long su = 0, sv = 0, sw = 0, outside = 0; rs = 21;
      for (i = 0; i < 64; i++) {
          uint32_t u, v, w; float r = rnd() * 0.5f * 24.0f * 0.57f, a = rnd() * TWO_PI;
          svpwm(r * cosf(a), r * sinf(a), 24.0f, 3000U, &u, &v, &w);
          su += (long)u; sv += (long)v; sw += (long)w; if (u > 3000UL || v > 3000UL || w > 3000UL) outside++;
      }
      data("svpwm_sum_u", su); data("svpwm_sum_v", sv); data("svpwm_sum_w", sw); data("svpwm_outside_period", outside); }
    // 4. PI with limits: 200 steps of a square-wave error
    { PID_Controller_t p; float out = 0.0f; sum = 0;
      p.kp = 0.5f; p.ki = 40.0f; p.kd = 0.0f; p.integral = 0.0f; p.out_max = 8.0f; p.out_min = -8.0f; p.ts = 0.00005f; p.e_deadband = 0.0f; p.last_error = 0.0f; p.d_alpha_filter = 0.0f; p.d_filtered = 0.0f; p.d_max = 0.0f; p.mv = 0.0f;
      for (i = 0; i < 200; i++) { float e = ((i / 50) & 1) ? -3.0f : 3.0f; out = pi_control(&p, e); sum += q(out); }
      data("pi_sum", sum); data("pi_last_x1000", q(out)); }
    // 5. second-order LPF, 200 samples of a square wave
    { SecondOrderLPF f; float y = 0.0f; sum = 0; second_order_lpf_init(&f, 200.0f, 20000.0f);
      for (i = 0; i < 200; i++) { y = second_order_lpf_update(&f, ((i / 40) & 1) ? 0.0f : 1.0f); sum += q(y); }
      data("lpf_sum", sum); data("lpf_last_x1000", q(y)); }
    // 6. PLL tracking an angle that turns at 300 rad/s, 1000 updates at 20 kHz
    { pll_t p; float th = 0.0f, est = 0.0f; pll_init(&p, 200.0f, 2000.0f, 1.0f, 1000.0f);
      for (i = 0; i < 1000; i++) { float err; th += 300.0f * 0.00005f; norm_angle_rad(&th); err = sinf(th - est); est = pll_update(&p, err, 0.00005f); }
      data("pll_est_theta_x1000", q(est)); data("pll_true_theta_x1000", q(th)); data("pll_omega_est_x1000", q(p.omega_est)); }
    // 7. sliding-mode observer: a synthetic 100 rad/s electrical rotation, 2000 updates; the angle after the run
    { smo_t o; float th = 0.0f; smo_init(&o, 0.5f, 0.001f, 4.0f, 0.00005f);
      for (i = 0; i < 2000; i++) {
          float vm = 6.0f, ie = 1.0f; th += 100.0f * 0.00005f; norm_angle_rad(&th);
          smo_update_arctan(&o, vm * cosf(th), vm * sinf(th), ie * cosf(th - 1.2f), ie * sinf(th - 1.2f));
      }
      data("smo_angle_x1000", q(smo_get_rotor_angle(&o))); data("smo_omega_x1000", q(smo_get_omega(&o))); }
}

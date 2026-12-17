/* SPDX-License-Identifier: BSD-3-Clause
 * lockin: a portable fixed-point digital lock-in (IQ demodulator). Plain C99, integers only, no board code, no
 * floating point, no division in the per-sample path. Measures the amplitude and phase of one frequency in a stream of
 * ADC samples.
 *
 * Model. The input is x[n] = DC + A * cos(2*pi*f*n/fs + phi) + noise, with 16-bit signed samples. The reference is
 * generated inside the library from a 32-bit phase accumulator: c[n] = cos(P[n]), s[n] = sin(P[n]), P[n+1] = P[n] + step,
 * P[0] = phase0 (a full turn is 2^32). Per sample the library adds x*c, x*s, x, c, s and x*x. After N samples it
 * returns I = sum(x*c) - sum(x)*sum(c)/N and Q = -(sum(x*s) - sum(x)*sum(s)/N), so a constant offset (the DC of the
 * input) is removed exactly even when the reference is not perfectly zero-mean, and
 *     A = 2*hypot(I,Q)/N/32768,   phi = atan2(Q, I)   (phi is relative to cos(P) at sample 0).
 * Accuracy needs a whole number of reference cycles in N samples: step*N should be a multiple of 2^32 (see
 * lockin_step_from_cycles and lockin_whole_cycles). Otherwise the window leaks and the amplitude reads low.
 *
 * Limits. N is at most LOCKIN_MAX_N. Samples are int16 (a 12-bit ADC code is fine). Reference resolution is Q15 with
 * linear interpolation in a 256-entry quarter-wave table (worst error about one Q15 count: 1.05 in the host test). */
#ifndef LOCKIN_H
#define LOCKIN_H
#include <stdint.h>

#define LOCKIN_MAX_N 32768u   /* longest window; keeps the 32-bit sums of x and of the reference from overflowing */

typedef struct {
    uint32_t step;      /* reference phase advance per sample, in turns * 2^32 */
    uint32_t n_target;  /* samples per measurement */
    uint32_t phase;     /* running reference phase */
    uint32_t n;         /* samples accumulated so far */
    int64_t  sxc, sxs;  /* sum x*c, sum x*s (c, s in Q15) */
    int64_t  sxx;       /* sum x*x */
    int32_t  sx;        /* sum x */
    int32_t  sc, ss;    /* sum c, sum s */
} lockin_t;

typedef struct {
    int32_t  i_q8, q_q8;   /* in-phase and quadrature amplitude, counts * 256 */
    uint32_t mag_q8;       /* amplitude A, counts * 256 */
    int32_t  phase_q32;    /* phi in turns * 2^32, wraps at +-0.5 turn (int32 range) */
    int32_t  dc_q8;        /* mean of x, counts * 256 */
    uint32_t var_q8;       /* variance of x about its mean, counts^2 * 256 (the whole signal, not just the noise) */
} lockin_result_t;

/* Reference. Full turn = 2^32. Return Q15 (-32767..32767). */
int32_t lockin_sin(uint32_t phase);
int32_t lockin_cos(uint32_t phase);

/* step for k whole cycles in n samples: round(k * 2^32 / n). */
uint32_t lockin_step_from_cycles(uint32_t k, uint32_t n);
/* Nonzero when n samples at step end within n phase units (n / 2^32 turn) of a whole number of turns. */
int lockin_whole_cycles(uint32_t step, uint32_t n);

/* Start a new window: clears the sums and sets the reference phase (usually 0). n_target must be 1..LOCKIN_MAX_N. */
void lockin_start(lockin_t *l, uint32_t step, uint32_t n_target, uint32_t phase0);
/* Add one sample. Returns 1 when the window is complete (n_target samples taken), else 0. Further pushes are ignored
 * until lockin_start is called again. */
int lockin_push(lockin_t *l, int16_t x);
/* Result of the last complete window. Division happens here, once per window. */
void lockin_result(const lockin_t *l, lockin_result_t *r);

/* Phase in milli-degrees, -180000..+180000, from a phase_q32. */
int32_t lockin_phase_mdeg(int32_t phase_q32);

#endif

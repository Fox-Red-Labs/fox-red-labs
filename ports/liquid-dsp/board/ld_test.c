// liquid-dsp blocks, one file for the chip and for the Mac. Platform hooks (ld_cycles, ld_puts) come from main.c or host/ld_ref.c.
// Every input is made from integer arithmetic and exact float adds and multiplies by powers of two, so the chip and the Mac start from
// identical bits; the library code is built the same way on both (no fused multiply-add, no SIMD).
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <complex.h>
#include "liquid.h"
#include "ld_test.h"

// ---------------------------------------------------------------- deterministic inputs
static uint32_t lcg_state;
static void lcg_seed(uint32_t s) { lcg_state = s; }
static uint32_t lcg_next(void) { lcg_state = lcg_state * 1664525u + 1013904223u; return lcg_state; }
// uniform in [-0.5, 0.5): 24 bits times 2^-24, exact
static float urand(void) { return (float)(int32_t)(lcg_next() >> 8) * (1.0f / 16777216.0f) - 0.5f; }
// approximately Gaussian, unit variance: sum of 12 uniforms (variance 12/12 = 1); only adds, so bit-identical everywhere
static float grand(void) { float s = 0.0f; for (int i = 0; i < 12; i++) s += urand(); return s; }

// ---------------------------------------------------------------- output
static char line[512];
static void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void say(const char* fmt, ...)
{
    va_list ap; va_start(ap, fmt); vsnprintf(line, sizeof line, fmt, ap); va_end(ap); ld_puts(line);
}
static uint32_t crc32_words(const uint32_t* w, unsigned n)
{
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned i = 0; i < n; i++) {
        c ^= w[i];
        for (int k = 0; k < 32; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
// one block result: summary line, then the output as IEEE bit patterns (the host compares these)
static void emit(const char* name, const float* d, unsigned n, uint32_t cyc, unsigned units, const char* unit)
{
    uint32_t w[1024]; if (n > 1024) n = 1024;
    memcpy(w, d, 4u * n);
    uint32_t per100 = units ? (uint32_t)(((uint64_t)cyc * 100u) / units) : 0;
    say("R %s n=%u crc=%08x cyc=%u units=%u unit=%s per=%u.%02u v=[%.7g %.7g %.7g %.7g]\n", name, n, (unsigned)crc32_words(w, n),
        (unsigned)cyc, units, unit, (unsigned)(per100 / 100), (unsigned)(per100 % 100), d[0], d[1], d[2], d[3]);
    for (unsigned i = 0; i < n; i += 16) {
        char b[16 * 9 + 40]; int p = snprintf(b, sizeof b, "D %s %u", name, i);
        for (unsigned j = i; j < i + 16 && j < n; j++) p += snprintf(b + p, sizeof b - p, " %08x", (unsigned)w[j]);
        b[p++] = '\n'; b[p] = 0; ld_puts(b);
    }
}
static void ptime(const char* label, uint32_t cyc) { say("P %s cyc=%u\n", label, (unsigned)cyc); }

// ---------------------------------------------------------------- blocks
#define NIN 512
static float x_r[NIN], y_r[NIN];
static liquid_float_complex x_c[NIN], y_c[NIN];

static void fill_real(void) { lcg_seed(12345); for (int i = 0; i < NIN; i++) x_r[i] = 0.5f * urand() + 0.25f * grand(); }
static void fill_cplx(void) { lcg_seed(777); for (int i = 0; i < NIN; i++) x_c[i] = 0.5f * urand() + _Complex_I * 0.5f * urand(); }

// (1) Kaiser design and FIR filter
static void block_fir(void)
{
    enum { NT = 41 };
    float h[NT];
    uint32_t t0 = ld_cycles();
    liquid_firdes_kaiser(NT, 0.2f, 60.0f, 0.0f, h);
    uint32_t t1 = ld_cycles();
    firfilt_rrrf q = firfilt_rrrf_create(h, NT);
    uint32_t t2 = ld_cycles();
    fill_real();
    uint32_t t3 = ld_cycles();
    firfilt_rrrf_execute_block(q, x_r, NIN, y_r);
    uint32_t t4 = ld_cycles();
    firfilt_rrrf_destroy(q);
    emit("firdes_kaiser", h, NT, t1 - t0, NT, "tap");
    emit("firfilt_rrrf", y_r, NIN, t4 - t3, NIN, "sample");
    ptime("firfilt_rrrf.create", t2 - t1);
}

// (2) Butterworth low-pass as a cascade of second-order sections
static void block_iir(void)
{
    uint32_t t0 = ld_cycles();
    iirfilt_rrrf q = iirfilt_rrrf_create_prototype(LIQUID_IIRDES_BUTTER, LIQUID_IIRDES_LOWPASS, LIQUID_IIRDES_SOS, 6, 0.15f, 0.0f, 1.0f, 60.0f);
    uint32_t t1 = ld_cycles();
    fill_real();
    uint32_t t2 = ld_cycles();
    iirfilt_rrrf_execute_block(q, x_r, NIN, y_r);
    uint32_t t3 = ld_cycles();
    iirfilt_rrrf_destroy(q);
    emit("iirfilt_rrrf", y_r, NIN, t3 - t2, NIN, "sample");
    ptime("iirfilt_rrrf.design_butter6", t1 - t0);
}

// (3) NCO and mixer: mix a complex block up by an NCO at 0.0371 cycles per sample, then back down; also the NCO's own cos output
static void block_nco(void)
{
    enum { N = 256 };
    uint32_t t0 = ld_cycles();
    nco_crcf q = nco_crcf_create(LIQUID_NCO);
    nco_crcf_set_frequency(q, 0.0371f * 6.2831853f);
    nco_crcf_set_phase(q, 0.25f);
    uint32_t t1 = ld_cycles();
    fill_cplx();
    uint32_t t2 = ld_cycles();
    nco_crcf_mix_block_up(q, x_c, y_c, N);
    uint32_t t3 = ld_cycles();
    emit("nco_crcf_mix_up", (float*)y_c, 2 * N, t3 - t2, N, "sample");
    nco_crcf_set_frequency(q, 0.0371f * 6.2831853f);
    nco_crcf_set_phase(q, 0.25f);
    nco_crcf_mix_block_down(q, y_c, y_c + N / 2, N / 2);   // down-mix the first half back
    emit("nco_crcf_mix_down", (float*)(y_c + N / 2), N, 0, 0, "sample");
    nco_crcf_destroy(q);
    ptime("nco_crcf.create_and_set", t1 - t0);
}

// (4) FFT through liquid's own code: 256 points (radix 2) and 240 points (mixed radix), forward
static void block_fft(void)
{
    static const unsigned sizes[2] = { 256, 240 };
    static const char* names[2] = { "fft_256", "fft_240" };
    for (int k = 0; k < 2; k++) {
        unsigned n = sizes[k];
        liquid_float_complex* x = (liquid_float_complex*)fft_malloc(n * sizeof(liquid_float_complex));
        liquid_float_complex* y = (liquid_float_complex*)fft_malloc(n * sizeof(liquid_float_complex));
        fill_cplx();
        for (unsigned i = 0; i < n; i++) x[i] = x_c[i];
        uint32_t t0 = ld_cycles();
        fftplan p = fft_create_plan(n, x, y, LIQUID_FFT_FORWARD, 0);
        uint32_t t1 = ld_cycles();
        fft_execute(p);
        uint32_t t2 = ld_cycles();
        fft_destroy_plan(p);
        emit(names[k], (float*)y, 2 * n, t2 - t1, n, "point");
        char lab[40]; snprintf(lab, sizeof lab, "%s.plan", names[k]); ptime(lab, t1 - t0);
        fft_free(x); fft_free(y);
    }
}

// (5) AGC: a complex tone whose amplitude steps from 0.02 to 0.5 to 0.1; the output and the final gain
static void block_agc(void)
{
    uint32_t t0 = ld_cycles();
    agc_crcf q = agc_crcf_create();
    agc_crcf_set_bandwidth(q, 0.05f);
    uint32_t t1 = ld_cycles();
    nco_crcf o = nco_crcf_create(LIQUID_NCO);
    nco_crcf_set_frequency(o, 0.05f * 6.2831853f);
    for (int i = 0; i < NIN; i++) {
        float a = i < 170 ? 0.02f : (i < 340 ? 0.5f : 0.1f);
        liquid_float_complex s; nco_crcf_cexpf(o, &s); nco_crcf_step(o);
        x_c[i] = a * s;
    }
    nco_crcf_destroy(o);
    uint32_t t2 = ld_cycles();
    agc_crcf_execute_block(q, x_c, NIN, y_c);
    uint32_t t3 = ld_cycles();
    float g = agc_crcf_get_gain(q);
    float rssi = agc_crcf_get_rssi(q);
    agc_crcf_destroy(q);
    emit("agc_crcf", (float*)y_c, 2 * NIN, t3 - t2, NIN, "sample");
    float fin[4] = { g, rssi, 0, 0 };
    emit("agc_crcf_final", fin, 4, 0, 0, "gain_rssi");
    ptime("agc_crcf.create", t1 - t0);
}

// (6) QPSK round trip: 400 symbols, RRC interpolator by 4 (m = 5, beta 0.35), noise from the fixed seed, RRC decimator, hard decisions.
// The pair has a delay of 2*m = 10 symbols, so symbol i comes back at output index i + 10. Errors are counted over symbols 0..389.
static void block_qpsk(void)
{
    enum { NS = 400, K = 4, M = 5, DLY = 2 * M, NERR = NS - DLY };
    static unsigned tx_sym[NS + DLY], rx_sym[NS + DLY];
    static liquid_float_complex sym[NS + DLY], up[K * (NS + DLY)], rx[K * (NS + DLY)], mf[NS + DLY];
    uint32_t cyc_mod = 0, cyc_int = 0, cyc_dec = 0, cyc_dem = 0, t;
    const unsigned NT = NS + DLY;
    modemcf mod = modemcf_create(LIQUID_MODEM_QPSK);
    firinterp_crcf itp = firinterp_crcf_create_prototype(LIQUID_FIRFILT_RRC, K, M, 0.35f, 0.0f);
    firdecim_crcf dec = firdecim_crcf_create_prototype(LIQUID_FIRFILT_RRC, K, M, 0.35f, 0.0f);
    lcg_seed(2024);
    for (unsigned i = 0; i < NT; i++) tx_sym[i] = (i < NS) ? (lcg_next() >> 16) & 3u : 0u;
    t = ld_cycles();
    for (unsigned i = 0; i < NT; i++) modemcf_modulate(mod, tx_sym[i], &sym[i]);
    cyc_mod = ld_cycles() - t;
    t = ld_cycles();
    firinterp_crcf_execute_block(itp, sym, NT, up);
    cyc_int = ld_cycles() - t;
    // noise: sigma 0.65 per component on unit-energy symbols (0.707 per component), fixed seed; about 10 of 390 symbols come back wrong
    lcg_seed(99);
    for (unsigned i = 0; i < K * NT; i++) { float a = 0.65f * grand(), b = 0.65f * grand(); rx[i] = up[i] + a + _Complex_I * b; }
    t = ld_cycles();
    firdecim_crcf_execute_block(dec, rx, NT, mf);
    cyc_dec = ld_cycles() - t;
    t = ld_cycles();
    for (unsigned i = 0; i < NT; i++) modemcf_demodulate(mod, mf[i], &rx_sym[i]);
    cyc_dem = ld_cycles() - t;
    unsigned errs = 0;
    float symf[NERR], rxf[NERR];
    for (unsigned i = 0; i < NERR; i++) {
        symf[i] = (float)rx_sym[i + DLY]; rxf[i] = (float)tx_sym[i];
        if (rx_sym[i + DLY] != tx_sym[i]) errs++;
    }
    emit("qpsk_mf_out", (float*)mf, 2 * NT, cyc_dec, NT, "symbol");
    emit("qpsk_tx_iq", (float*)up, 2 * 2 * 100, cyc_int, NT, "symbol");   // first 200 samples of the shaped signal
    emit("qpsk_rx_symbols", symf, NERR, cyc_dem, NT, "symbol");
    float e[4] = { (float)errs, (float)NERR, 0, 0 };
    emit("qpsk_errors", e, 4, 0, 0, "count");
    ptime("modemcf_modulate.per_symbol_x_all", cyc_mod);
    modemcf_destroy(mod); firinterp_crcf_destroy(itp); firdecim_crcf_destroy(dec);
}

void ld_run_all(void)
{
    ld_puts("B begin\n");
    block_fir();
    block_iir();
    block_nco();
    block_fft();
    block_agc();
    block_qpsk();
    ld_puts("B end\n");
}

/*
 * Occupancy model timing on the LP-MSPM0G3507, bare metal, 80 MHz (SysConfig of TI example
 * sysctl_mclk_syspll). Links the four model archives that build_occ.sh makes from models/. For each model: all 20 test vectors checked against expected class and logits,
 * then cycles for run_q (network), quantize_input, and run (both), best of 5 per vector.
 */
#include "ti_msp_dl_config.h"
#include <stdint.h>
#include "bench_timer.h"
#include "occ_cnn_500.h"
#include "occ_cnn_500/test_vectors.h"
#include "occ_cnn_2k.h"
#include "occ_cnn_2k/test_vectors.h"
#include "occ_cnn_8k.h"
#include "occ_cnn_8k/test_vectors.h"
#include "occ_cnn_30k.h"
#include "occ_cnn_30k/test_vectors.h"

#define NM 4
typedef struct {
    uint32_t bad;          /* mismatches: class or any logit, over 20 vectors (0 = pass) */
    uint32_t class_ok;     /* vectors whose class matched */
    uint32_t runq_min, runq_max;   /* cycles, best of 5 per vector, min and max over vectors */
    uint32_t quant_min, quant_max;
    uint32_t run_min, run_max;
} res_t;
volatile struct {
    uint32_t magic;        /* 0x0CC00001 when done */
    uint32_t cpuclk_hz;
    uint32_t timer_overhead;
    res_t m[NM];
} occ;

typedef void (*qfn)(const float *, int8_t *);
typedef void (*rqfn)(const int8_t *, int8_t *);
typedef int (*rfn)(const float *, int8_t *);

static void bench(int idx, qfn quant, rqfn runq, rfn run, const float (*x)[128],
                  const uint8_t *ecls, const int8_t (*elog)[4])
{
    res_t r = {0, 0, UINT32_MAX, 0, UINT32_MAX, 0, UINT32_MAX, 0};
    int8_t q[128], lg[4];
    for (int v = 0; v < 20; v++) {
        int c = run(x[v], lg);
        int ok = (c == ecls[v]);
        r.class_ok += ok;
        r.bad += !ok;
        for (int k = 0; k < 4; k++) r.bad += (lg[k] != elog[v][k]);
        uint32_t bq = UINT32_MAX, bz = UINT32_MAX, br = UINT32_MAX;
        for (int t = 0; t < 5; t++) {
            uint64_t t0 = bench_cycles(); quant(x[v], q); uint64_t t1 = bench_cycles();
            runq(q, lg); uint64_t t2 = bench_cycles();
            (void)run(x[v], lg); uint64_t t3 = bench_cycles();
            if (t1 - t0 < bz) bz = (uint32_t)(t1 - t0);
            if (t2 - t1 < bq) bq = (uint32_t)(t2 - t1);
            if (t3 - t2 < br) br = (uint32_t)(t3 - t2);
        }
        for (int k = 0; k < 4; k++) r.bad += (lg[k] != elog[v][k]); /* run_q path gives same logits */
        if (bq < r.runq_min) r.runq_min = bq; if (bq > r.runq_max) r.runq_max = bq;
        if (bz < r.quant_min) r.quant_min = bz; if (bz > r.quant_max) r.quant_max = bz;
        if (br < r.run_min) r.run_min = br; if (br > r.run_max) r.run_max = br;
    }
    occ.m[idx] = r;
}

int main(void)
{
    SYSCFG_DL_init();
    bench_timer_start();
    occ.cpuclk_hz = CPUCLK_FREQ;
    { uint64_t a = bench_cycles(); uint64_t b = bench_cycles(); occ.timer_overhead = (uint32_t)(b - a); }
    bench(0, occ_cnn_500_quantize_input, occ_cnn_500_run_q, occ_cnn_500_run, occ_cnn_500_test_x, occ_cnn_500_test_expected_class, occ_cnn_500_test_expected_logits);
    bench(1, occ_cnn_2k_quantize_input, occ_cnn_2k_run_q, occ_cnn_2k_run, occ_cnn_2k_test_x, occ_cnn_2k_test_expected_class, occ_cnn_2k_test_expected_logits);
    bench(2, occ_cnn_8k_quantize_input, occ_cnn_8k_run_q, occ_cnn_8k_run, occ_cnn_8k_test_x, occ_cnn_8k_test_expected_class, occ_cnn_8k_test_expected_logits);
    bench(3, occ_cnn_30k_quantize_input, occ_cnn_30k_run_q, occ_cnn_30k_run, occ_cnn_30k_test_x, occ_cnn_30k_test_expected_class, occ_cnn_30k_test_expected_logits);
    occ.magic = 0x0CC00001u;
    while (1) {
        __WFI();
    }
}

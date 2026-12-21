/*
 * Room-occupancy model timing on a Cortex-M33 LaunchPad (MSPM33C321A, AM13E230), bare metal.
 * Same method as mspm0l1306/bench/edgeai/main.c so the rows compare: all 20 test vectors checked
 * against the expected class and all 4 logits, then cycles for run_q (network), quantize_input
 * and run (both), best of 5 per vector. Build with -DM=occ_cnn_8k etc. and the model's plain-C
 * source (occ_cnn_*.c) compiled for this core, not the M0+ archive.
 * BOARD_HEADER (and AM13_DEVICE_INIT on the AM13E230) come from the build script; results stay in RAM (struct occ).
 */
#ifdef AM13_DEVICE_INIT
#include "device.h"
#endif
#include BOARD_HEADER
#include <stdint.h>
#include "../m33_timer.h"
#define STR2(x) #x
#define STR(x) STR2(x)
#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)
#include STR(M.h)
#include "test_vectors.h"

typedef struct {
    uint32_t bad;          /* mismatches: class or any logit, over 20 vectors (0 = pass) */
    uint32_t class_ok;
    uint32_t runq_min, runq_max;
    uint32_t quant_min, quant_max;
    uint32_t run_min, run_max;
} res_t;

volatile struct {
    uint32_t magic;        /* 0x0CC00001 when done */
    uint32_t cpu_hz;
    uint32_t timer_overhead;
    res_t r;
} occ;

int main(void)
{
#ifdef AM13_DEVICE_INIT
    Device_Init();          /* AM13E230: the SDK's board start-up before SysConfig's */
#endif
    SYSCFG_DL_init();
    bench_timer_start();
    occ.cpu_hz = CPU_HZ;
    { uint64_t a = bench_cycles(); uint64_t b = bench_cycles(); occ.timer_overhead = (uint32_t)(b - a); }
    res_t r = {0, 0, UINT32_MAX, 0, UINT32_MAX, 0, UINT32_MAX, 0};
    int8_t q[128], lg[4];
    for (int v = 0; v < 20; v++) {
        int c = CAT(M, _run)(CAT(M, _test_x)[v], lg);
        int ok = (c == CAT(M, _test_expected_class)[v]);
        r.class_ok += ok;
        r.bad += !ok;
        for (int k = 0; k < 4; k++) r.bad += (lg[k] != CAT(M, _test_expected_logits)[v][k]);
        uint32_t bq = UINT32_MAX, bz = UINT32_MAX, br = UINT32_MAX;
        for (int t = 0; t < 5; t++) {
            uint64_t t0 = bench_cycles(); CAT(M, _quantize_input)(CAT(M, _test_x)[v], q); uint64_t t1 = bench_cycles();
            CAT(M, _run_q)(q, lg); uint64_t t2 = bench_cycles();
            (void)CAT(M, _run)(CAT(M, _test_x)[v], lg); uint64_t t3 = bench_cycles();
            if (t1 - t0 < bz) bz = (uint32_t)(t1 - t0);
            if (t2 - t1 < bq) bq = (uint32_t)(t2 - t1);
            if (t3 - t2 < br) br = (uint32_t)(t3 - t2);
        }
        for (int k = 0; k < 4; k++) r.bad += (lg[k] != CAT(M, _test_expected_logits)[v][k]);
        if (bq < r.runq_min) r.runq_min = bq;
        if (bq > r.runq_max) r.runq_max = bq;
        if (bz < r.quant_min) r.quant_min = bz;
        if (bz > r.quant_max) r.quant_max = bz;
        if (br < r.run_min) r.run_min = br;
        if (br > r.run_max) r.run_max = br;
    }
    occ.r = r;
    occ.magic = 0x0CC00001u;
    while (1) {
        __WFI();
    }
}

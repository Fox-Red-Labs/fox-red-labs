#ifndef DSP_BENCH_H_
#define DSP_BENCH_H_
#include <stdint.h>
#define N_TESTS 11
/* Results the debugger reads. One row per test: best-of-5 net cycles, and max error in LSBs
   (row 10, the float FFT: worst absolute error over the largest reference value, times 1e9). */
typedef struct { uint32_t cycles; uint32_t maxerr; } dsp_row_t;
typedef struct {
    uint32_t magic;      /* 0xD59B0001 when every test is done */
    uint32_t cpuclk_hz;
    uint32_t overhead;   /* cycles of two back-to-back timer reads, already subtracted from every row */
    uint32_t n_tests;
    dsp_row_t row[N_TESTS];
} dsp_result_t;
extern volatile dsp_result_t dsp_result;
void dsp_run_all(void);
#endif

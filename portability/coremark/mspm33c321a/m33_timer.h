/*
 * m33_timer.h: CPU cycle counter for bare-metal Cortex-M33 benchmarks (MSPM33C321A, AM13E230).
 * Uses the DWT cycle counter (CYCCNT), which counts every CPU clock with no interrupt. It is
 * 32 bits: at 160 MHz it wraps after 26.8 s, at 200 MHz after 21.5 s, so every timed region here
 * is kept well under that (CoreMark is sized to about 10 s). bench_cycles() returns uint64_t so
 * the callers match the MSPM0 harnesses (mspm0l1306/bench/common/bench_timer.h).
 * Needs the CMSIS core header for the device (core_cm33.h through the SDK's device header).
 */
#ifndef M33_TIMER_H_
#define M33_TIMER_H_
#include <stdint.h>

static inline void bench_timer_start(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   /* enable the trace block that holds DWT */
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static inline uint64_t bench_cycles(void)
{
    return (uint64_t)DWT->CYCCNT;
}
#endif

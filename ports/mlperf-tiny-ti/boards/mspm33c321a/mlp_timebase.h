/* SPDX-License-Identifier: BSD-3-Clause
 *
 * The microsecond clock arithmetic of the LP-MSPM33C321A port, kept free of hardware so a test on the Mac can run it.
 * SysTick counts the CPU clock down from LOAD to 0 and raises its interrupt at each reload; the interrupt adds one to a
 * millisecond count. A reading is the millisecond count times 1,000 plus the ticks since the last reload divided by
 * the ticks in a microsecond. A 32-bit cycle counter would wrap every 26.8 s at 160 MHz; this one is exact for the
 * 71.6 minutes it takes the 32-bit result to wrap, and the millisecond count itself lasts 49 days.
 *
 * pend: the SysTick "pending" bit is set. A reload happened and the interrupt has not run yet, so ms is one behind.
 */
#ifndef MLP_TIMEBASE_H_
#define MLP_TIMEBASE_H_
#include <stdint.h>

static inline uint32_t mlp_micros_calc(uint32_t ms, uint32_t systick_val, int pend, uint32_t ticks_per_ms, uint32_t ticks_per_us)
{
    uint32_t into = (ticks_per_ms - 1u) - systick_val;   /* ticks since the last reload, 0 to ticks_per_ms - 1 */
    if (pend) ms++;
    return ms * 1000u + into / ticks_per_us;
}
#endif

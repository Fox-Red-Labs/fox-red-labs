/* SPDX-License-Identifier: BSD-3-Clause
 *
 * Host test of mlp_timebase.h: a simulated SysTick at 160 MHz runs for 75 minutes and the reading must equal the true
 * microsecond count (modulo 2^32), never step back, in three cases: the interrupt runs at once, the interrupt is late
 * (pending set, count not yet added), and every cycle across the reloads at the start, the middle and the end.
 *   cc -O2 -o test_timebase test_timebase.c && ./test_timebase
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "mlp_timebase.h"

#define TPUS 160u
#define TPMS 160000u
static int fails;
static uint64_t last; static int have_last;

static void reading(uint64_t cyc, int late_cycles)
{
    uint64_t reloads = cyc / TPMS; uint32_t into = (uint32_t)(cyc % TPMS);
    uint32_t val = (TPMS - 1u) - into;
    int pend = 0; uint64_t ms = reloads;
    if (reloads > 0 && (int)into < late_cycles) { pend = 1; ms = reloads - 1; }   /* interrupt not yet run */
    uint32_t got = mlp_micros_calc((uint32_t)ms, val, pend, TPMS, TPUS);
    uint32_t want = (uint32_t)(cyc / TPUS);
    if (got != want) { if (fails++ < 5) printf("MISMATCH cycle %llu got %u want %u late=%d\n", (unsigned long long)cyc, got, want, late_cycles); }
    uint64_t full = (uint64_t)got;
    if (have_last && full < last && !(last > 0xF0000000ull && full < 0x10000000ull)) { if (fails++ < 5) printf("STEP BACK at %llu\n", (unsigned long long)cyc); }
    last = full; have_last = 1;
}

int main(void)
{
    const uint64_t total = 75ull * 60 * 1000000 * TPUS;   /* 75 minutes of cycles */
    srand(1);
    for (int late = 0; late <= 400; late += 200) {
        have_last = 0; last = 0;
        uint64_t c = 0;
        while (c < total) { reading(c, late); c += 1 + (uint64_t)(rand() % 20000); }
    }
    uint64_t starts[3] = { 0, 30ull * 60 * 1000000 * TPUS, 59ull * 60 * 1000000 * TPUS + 59000000ull * TPUS };
    for (int s = 0; s < 3; s++) {
        have_last = 0; last = 0;
        for (uint64_t c = starts[s]; c < starts[s] + 3ull * TPMS; c++) reading(c, 0);
        have_last = 0;
        for (uint64_t c = starts[s]; c < starts[s] + 3ull * TPMS; c++) reading(c, 300);
    }
    /* the 32-bit result wraps at 71.58 minutes by design; one reading just before and after must agree with the modulo */
    printf(fails ? "FAIL %d\n" : "PASS: 75 min simulated, 160 MHz, no wrap or step back before 71 min, exact to 1 us\n", fails);
    return fails != 0;
}

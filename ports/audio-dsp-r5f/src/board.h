/* Shared board layer for the R5F audio benchmarks on the LP-AM243 (R5F core 0, RAM image, bare metal).
 * Console: UART0 at 115200 (set up by the SDK's System_init). Timing: the R5F's PMU cycle counter, interrupts off. */
#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef HOST_BUILD
#include <time.h>
static inline uint32_t pmu(void) { return 0; }
static inline void say(const char *s) { fputs(s, stdout); }
#define BUF
#else
static inline uint32_t pmu(void) { uint32_t v; __asm__ volatile("mrc p15, 0, %0, c9, c13, 0" : "=r"(v)); return v; }
void say(const char *s);
/* working buffers: .bss.bench_buf is placed in cached RAM (MSRAM) or in the second tightly coupled memory (BTCM) by the linker file */
#define BUF __attribute__((section(".bss.bench_buf"), aligned(32)))
#endif

extern char obuf[512];
#define SAY(...) do { snprintf(obuf, sizeof obuf, __VA_ARGS__); say(obuf); } while (0)

#define MAXIT 64
/* time `n` calls: warm = untimed warm-up calls, `pre` runs untimed before every timed call (data arrival), `fn` is the block.
 * Prints one T line: min, median, max, mean of the cycle deltas. Returns the median. */
typedef void (*bfn)(void *);
uint32_t bench_run(const char *name, const char *place, int warm, int n, bfn pre, bfn fn, void *arg);
/* report min/median/max/mean of n recorded cycle deltas (sorts d). Returns the median. */
uint32_t report_T(const char *name, const char *place, uint32_t *d, int n);
/* print a block of 32-bit words as hex lines: OUT <name> <count> then lines "O <hex>..." */
void dump_words(const char *name, const uint32_t *w, int n);
void dump_s16(const char *name, const int16_t *w, int n);
void board_init(const char *image);
void board_calibrate(void);
void board_done(void);
uint32_t timer25(void);   /* free-running 25 MHz timer: a second time base for rechecks */
uint32_t crc32_upd(uint32_t c, const void *p, int n);
void interrupts_off(void);
#endif

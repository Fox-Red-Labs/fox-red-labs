/* Shared harness for the third-party benchmark images: UART0 output, cycle counter, RAM results. */
#ifndef TB_H_
#define TB_H_
#include <stdint.h>
#include <stddef.h>

/* Bring up the 80 MHz clock, UART0 (PA10 TX, 115200 8N1) and the SysTick cycle counter,
 * then print "BENCH START <image>". */
void tb_start(const char *image);
/* CPU cycles since tb_start() (bench_cycles() from sdk-common/bench_timer.h). */
uint64_t tb_now(void);
/* One result line: R,<suite>,<test>,<cycles>,<ok|FAIL>,<note>. Also stored in RAM. */
void tb_result(const char *suite, const char *test, uint64_t cycles, int ok, const char *note);
/* Print "BENCH DONE", drain the UART, then loop forever (no breakpoint). */
void tb_done(void) __attribute__((noreturn));

void tb_puts(const char *s);
void tb_putc(char c);

/* Stack high-water mark: paint free stack, run the code, then ask how deep it went.
 * Linker symbols __stack (low end) and __STACK_END (top) come from the TI linker command file. */
void tb_stack_paint(void);
uint32_t tb_stack_used(void);   /* bytes used since the last paint */
uint32_t tb_stack_size(void);

/* Tiny note builder. Notes must not contain commas. */
typedef struct { char b[120]; unsigned n; } tb_note_t;
#define TB_NOTE(name) tb_note_t name = { {0}, 0 }
void tb_ns(tb_note_t *n, const char *s);
void tb_nu(tb_note_t *n, uint32_t v);
void tb_nx(tb_note_t *n, uint32_t v);          /* 8 hex digits */

/* Time `stmt` `reps` times for a total of `n` inner runs each; leaves best cycles in `var`. */
#define TB_BEST(var, reps, stmt)                                         \
	do {                                                             \
		uint32_t tb_best_ = 0xFFFFFFFFu;                         \
		for (int tb_r_ = 0; tb_r_ < (reps); tb_r_++) {           \
			uint64_t tb_t0_ = tb_now();                      \
			__asm volatile("" ::: "memory");                 \
			stmt;                                            \
			__asm volatile("" ::: "memory");                 \
			uint32_t tb_dt_ = (uint32_t)(tb_now() - tb_t0_); \
			if (tb_dt_ < tb_best_) tb_best_ = tb_dt_;        \
		}                                                        \
		(var) = tb_best_;                                        \
	} while (0)

#endif

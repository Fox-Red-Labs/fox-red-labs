/*
 * tb.h: harness for the CC2340R5 and CC1354P10 bench images (NoRTOS, TI drivers).
 *
 * Same API and the same output lines as mspm0g3507/third-party-bench/common/tb.h, so the
 * test files port with few changes and the same parser reads every board:
 *
 *   BENCH START <image>
 *   I,<key>,<value>[,<note>]                    information
 *   R,<suite>,<test>,<cycles>,<ok|FAIL>,<note>  one measurement (cycles 0 = a check only)
 *   BENCH DONE
 *
 * Output goes to the XDS110 backchannel UART (CONFIG_UART2_0) at 115200 8N1, \r\n line ends.
 * Nothing is printed while a test runs: every line goes into a RAM log and the whole report is sent
 * by tb_done(), then sent again every 10 seconds with a new I,pass line, so a listener that starts
 * late still gets a complete report. I,build carries the build id, so a capture can prove which
 * image produced it (the "WRONG IMAGE" check in run.sh).
 */
#ifndef TB_H_
#define TB_H_
#include <stdint.h>
#include <stddef.h>

/* Open the UART, keep the CPU awake (standby and idle disallowed, so SysTick counts every cycle),
 * start the cycle counter, record the standard I lines. */
void tb_start(const char *image);
/* CPU cycles since tb_start(). */
uint64_t tb_now(void);
uint32_t tb_cpu_hz(void);
/* One result line: R,<suite>,<test>,<cycles>,<ok|FAIL>,<note>. Notes must not contain commas. */
void tb_result(const char *suite, const char *test, uint64_t cycles, int ok, const char *note);
/* One information line: I,<key>,<printf text>. */
void tb_info(const char *key, const char *fmt, ...);
/* Send the report, then repeat it every 10 s forever. */
void tb_done(void) __attribute__((noreturn));
/* Print one line at once (progress before a long test); not stored, not repeated. */
void tb_say(const char *s);

/* Stack high-water mark: paint free stack, run the code, then ask how deep it went.
 * __stack (low end) and __STACK_END (top) come from the TI linker. */
void tb_stack_paint(void);
uint32_t tb_stack_used(void);
uint32_t tb_stack_size(void);

/* Tiny note builder. */
typedef struct { char b[120]; unsigned n; } tb_note_t;
#define TB_NOTE(name) tb_note_t name = { {0}, 0 }
void tb_ns(tb_note_t *n, const char *s);
void tb_nu(tb_note_t *n, uint32_t v);
void tb_nx(tb_note_t *n, uint32_t v);          /* 8 hex digits */

/* Time `stmt` `reps` times; leaves the best cycles in `var`. Includes one tb_now() call. */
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

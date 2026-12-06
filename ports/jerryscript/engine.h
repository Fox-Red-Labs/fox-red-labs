/* Shared by the Mac host build and the LP-MSPM33C321A image: the JerryScript port functions, the global
 * functions the tests use, and "run this text". The host and the board each supply the six js_* hooks. */
#ifndef FRL_JS_ENGINE_H
#define FRL_JS_ENGINE_H
#include <stdint.h>
#include <stddef.h>

/* supplied by host/host_main.c or board/board.c */
void js_putc(int c);               /* one byte to the console */
uint32_t js_cycles(void);          /* free-running 32-bit counter at the CPU clock (host: scaled nanoseconds) */
uint32_t js_millis(void);
uint32_t js_cpu_hz(void);
void js_reset(void);               /* board: system reset; host: exit */
void js_fatal_hook(int code);      /* never returns */
void js_run_state(int running);    /* called with 1 before a script starts (clears any stop request) and 0 after it ends */
int js_break_requested(void);      /* nonzero once Ctrl-C arrived while a script was running; read by the VM halt callback */

/* provided by engine.c */
void js_engine_init(void);                         /* jerry_init plus print, gc, heap, cycles, millis, reset */
int js_run(const char *src, size_t len, int echo_value); /* parse and run; 0 ok, 1 exception (already printed) */
void js_puts(const char *s);
void js_print_u32(uint32_t v);
#endif

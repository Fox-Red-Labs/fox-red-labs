/* Class B style self-tests (the kind IEC 60730 Annex H asks for), portable C. The ST names a Class B user knows are in stl_st_names.h.
 * Each test returns STL_PASS or STL_FAIL; none of them prints. The port functions at the bottom are the only chip-specific part. */
#ifndef STL_H
#define STL_H
#include <stdint.h>
#include <stddef.h>
typedef enum { STL_RUNNING = 0, STL_PASS = 1, STL_FAIL = 2, STL_CTRL_FLOW_ERROR = 3 } stl_status_t;

/* control flow: a counter and its inverse, moved by a different amount in every test, checked against the sum a complete pass makes */
extern volatile uint32_t stl_flow, stl_flow_inv;
void stl_flow_reset(void);
void stl_flow_step(uint32_t id);
int  stl_flow_ok(uint32_t expected_total);           /* 1 when flow + inverse agree and equal the total */

/* CPU registers (Cortex-M0+ in this build; on other cores a port supplies its own) */
stl_status_t stl_cpu_test(void);

/* RAM: March C- over a word range. The range must not hold the stack, the caller's frame or any live data. */
stl_status_t stl_ram_march_c_full(volatile uint32_t *base, uint32_t words);
/* Transparent version for run time: tests `words` words at a time in place and puts the content back. cursor advances, wraps at the end. */
stl_status_t stl_ram_march_c_transparent(volatile uint32_t *base, uint32_t total_words, uint32_t chunk_words, uint32_t *cursor);

/* flash: CRC-32 (polynomial 0x04C11DB7, start 0xFFFFFFFF, 32-bit words, no reflection: ST's hardware CRC default, CRC-32/MPEG-2) */
uint32_t stl_crc32_update(uint32_t crc, const uint32_t *words, uint32_t nwords);
typedef struct { const uint32_t *p; const uint32_t *end; uint32_t crc; } stl_crc_run_t;
void stl_crc_run_init(stl_crc_run_t *r, const uint32_t *start, const uint32_t *end);
stl_status_t stl_crc_run_step(stl_crc_run_t *r, uint32_t words_per_step, uint32_t reference);   /* STL_RUNNING until done, then PASS or FAIL */

/* clock: the CPU clock against an independent reference, as a ratio */
stl_status_t stl_clock_judge(uint32_t measured_hz, uint32_t expected_hz, uint32_t tolerance_ppm);
extern uint32_t stl_port_clock_hz(void);              /* port: MCLK in Hz, counted against an independent clock */

/* watchdog: reset on purpose, read the reset cause on the next boot */
typedef struct { uint32_t magic, magic_inv; } stl_wdg_marker_t;   /* lives in a RAM section the startup does not clear */
/* A chip whose RAM does not survive the watchdog reset keeps the marker elsewhere: the port loads it into *m at the start of the test and stores it after each change (weak no-ops here). */
void stl_port_marker_load(stl_wdg_marker_t *m);
void stl_port_marker_store(const stl_wdg_marker_t *m);
stl_status_t stl_wdg_selftest(stl_wdg_marker_t *m);           /* first boot: arms and does not return; second boot: checks the cause */
extern int      stl_port_reset_was_wdt(void);
extern void     stl_port_wdg_arm_short(void);                 /* arm the watchdog with a period of a few ms and stop feeding */
extern void     stl_port_wdg_disarm_or_feed(void);

/* stack */
stl_status_t stl_stack_check(const uint32_t *bottom, uint32_t words);       /* a pattern at the bottom of the stack area is intact */
void stl_stack_paint(uint32_t *bottom, uint32_t words);

/* the three entry points a main program uses */
typedef struct { uint32_t cpu, ram, crc, clock, wdg, stack, flow; } stl_report_t;
#endif

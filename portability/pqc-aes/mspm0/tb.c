/* Harness implementation. Includes the proven bench_timer.h once (it defines SysTick_Handler). */
#include "ti_msp_dl_config.h"
#include <ti/driverlib/dl_uart_main.h>
#include "bench_timer.h"
#include "tb.h"

#ifndef TB_MAX_RESULTS
#define TB_MAX_RESULTS 40
#endif

volatile struct {
	uint32_t magic;   /* 0x7141E002 when BENCH DONE was reached */
	uint32_t count;
	uint32_t fails;
	uint32_t cpuclk_hz;
	struct { char test[20]; uint32_t cycles; uint32_t ok; } e[TB_MAX_RESULTS];
} tb_res;

#ifdef TB_RAMLOG
/* Boards with the backchannel off: the report is also kept in RAM so it can be read over the probe. */
volatile char tb_ramlog[TB_RAMLOG];
volatile uint32_t tb_ramlog_n;
#endif

void tb_putc(char c)
{
#ifdef TB_RAMLOG
	if (tb_ramlog_n < TB_RAMLOG) tb_ramlog[tb_ramlog_n++] = c;
#endif
	DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)c);
}

void tb_puts(const char *s)
{
	while (*s) tb_putc(*s++);
}

static void put_u64(uint64_t v)
{
	char b[21]; int i = 0;
	do { b[i++] = (char)('0' + (uint32_t)(v % 10U)); v /= 10U; } while (v);
	while (i) tb_putc(b[--i]);
}

void tb_ns(tb_note_t *n, const char *s)
{
	while (*s && n->n < sizeof n->b - 1) n->b[n->n++] = *s++;
	n->b[n->n] = 0;
}

void tb_nu(tb_note_t *n, uint32_t v)
{
	char t[11]; int i = 0;
	do { t[i++] = (char)('0' + v % 10U); v /= 10U; } while (v);
	while (i && n->n < sizeof n->b - 1) n->b[n->n++] = t[--i];
	n->b[n->n] = 0;
}

void tb_nx(tb_note_t *n, uint32_t v)
{
	for (int s = 28; s >= 0 && n->n < sizeof n->b - 1; s -= 4)
		n->b[n->n++] = "0123456789abcdef"[(v >> s) & 15U];
	n->b[n->n] = 0;
}

uint64_t tb_now(void)
{
	return bench_cycles();
}

extern uint32_t __stack;      /* low end of .stack (linker-defined) */
extern uint32_t __STACK_END;  /* top of .stack */

void tb_stack_paint(void)
{
	uint32_t *p = &__stack;
	uint32_t sp;
	__asm volatile("mov %0, sp" : "=r"(sp));
	while ((uint32_t)p < sp - 64U) *p++ = 0xA5A5A5A5u;
}

uint32_t tb_stack_used(void)
{
	uint32_t *p = &__stack;
	while (p < &__STACK_END && *p == 0xA5A5A5A5u) p++;
	return (uint32_t)((uintptr_t)&__STACK_END - (uintptr_t)p);
}

uint32_t tb_stack_size(void)
{
	return (uint32_t)((uintptr_t)&__STACK_END - (uintptr_t)&__stack);
}

void tb_start(const char *image)
{
	SYSCFG_DL_init();
	bench_timer_start();
	tb_res.cpuclk_hz = CPUCLK_FREQ;
	tb_puts("BENCH START ");
	tb_puts(image);
	tb_puts("\r\n");
}

void tb_result(const char *suite, const char *test, uint64_t cycles, int ok, const char *note)
{
	tb_puts("R,"); tb_puts(suite);
	tb_putc(','); tb_puts(test);
	tb_putc(','); put_u64(cycles);
	tb_putc(','); tb_puts(ok ? "ok" : "FAIL");
	tb_putc(','); tb_puts(note ? note : "");
	tb_puts("\r\n");
	uint32_t i = tb_res.count;
	if (i < TB_MAX_RESULTS) {
		int k = 0;
		while (test[k] && k < 19) { tb_res.e[i].test[k] = test[k]; k++; }
		tb_res.e[i].test[k] = 0;
		tb_res.e[i].cycles = (uint32_t)cycles;
		tb_res.e[i].ok = ok ? 1U : 0U;
	}
	tb_res.count = i + 1U;
	if (!ok) tb_res.fails++;
}

void tb_done(void)
{
	tb_puts("BENCH DONE\r\n");
	while (DL_UART_Main_isBusy(UART_0_INST)) { }
	tb_res.magic = 0x7141E002u;
	while (1) {
		__WFI();
	}
}

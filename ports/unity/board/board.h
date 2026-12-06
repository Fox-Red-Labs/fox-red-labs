/* Board layer for Unity on the LP-MSPM0C1104. Plain C, no RTOS. */
#ifndef FRL_BOARD_H
#define FRL_BOARD_H
#include <stdint.h>

void     board_start(void);          /* UNITY_OUTPUT_START: clocks, UART, timers; waits for the host's 'g' */
void     board_done(void);           /* UNITY_OUTPUT_COMPLETE: prints the "#FRL" measurement lines, resets */
void     board_putc(int c);          /* UNITY_OUTPUT_CHAR: one byte to UART0 */
uint32_t board_cycles(void);         /* CPU cycles since start (TIMG8 on BUSCLK, 16 bit plus overflow count) */
uint32_t board_stack_peak(void);     /* bytes of stack ever used, from the paint */
uint32_t board_stack_size(void);
void     board_note(const char *key, uint32_t value);   /* prints "#FRL key=value" outside Unity's lines */
void     board_led(int on);
int      board_led_read(void);
#endif

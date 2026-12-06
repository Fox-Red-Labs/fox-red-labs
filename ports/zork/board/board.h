#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
void board_init(void);
void board_putc(uint8_t c);          /* blocking UART transmit */
int  board_getc(void);               /* -1 when nothing waits */
uint64_t board_ticks(void);          /* 32 ticks per microsecond (SysTick at 32 MHz plus a 1 ms count) */
void board_lcd_show(unsigned score, unsigned moves);   /* score on positions 1 to 3, moves on 4 to 6 */
void board_stack_paint(void);
uint32_t board_stack_free(void);     /* bytes of the stack never touched since board_stack_paint() */
#endif

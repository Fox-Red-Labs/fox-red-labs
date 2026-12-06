#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
void board_init(void);
void board_putc(uint8_t c);          /* blocking UART transmit */
int  board_getc(void);               /* -1 when nothing waits */
int  board_getc_wait(void);          /* blocks until a byte arrives */
uint32_t board_millis(void);         /* 1 kHz SysTick count since start */
uint64_t board_ticks(void);          /* 32 ticks per microsecond */
int  board_lcd_number(long v);       /* v 0..999999 right-justified on the six positions; 0 on success, -1 out of range */
void board_led_set(unsigned n, int on);   /* n = 1 red PB10, 2 green PB9 */
int  board_led_pin(unsigned n);      /* n = 1 or 2: the pin read through the input stage, 0 or 1; -1 for another n */
int  board_led_latch(unsigned n);    /* the output latch (DOUT) of the same pin */
uint32_t board_stack_free(void);
void board_stack_paint(void);
#endif

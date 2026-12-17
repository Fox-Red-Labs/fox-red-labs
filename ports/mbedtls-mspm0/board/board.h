#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
void board_init(void);
void board_putc(uint8_t c);          /* blocking UART transmit */
void board_tx_flush(void);           /* wait until the last stop bit has left the pin */
int  board_getc(void);               /* -1 when nothing waits */
uint32_t board_millis(void);         /* 1 kHz SysTick count since start */
uint32_t board_ticks(void);          /* 32 ticks per microsecond, wraps every 2^32 ticks (134 s); take differences */
uint64_t board_ticks64(void);        /* the same count without the wrap */
uint32_t board_stack_free(void);
void board_stack_paint(void);
void board_reset(void);
#endif

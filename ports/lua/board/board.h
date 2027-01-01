#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
void board_init(void);
void board_putc(int c);
int  board_getc(void);            /* -1 when nothing waits */
uint32_t board_ms(void);
uint32_t board_cycles(void);      /* DWT cycle counter, 32 bits */
void board_led(int which, int on);/* 0 red, 1 green, 2 blue */
int  board_led_get(int which);
void board_reset(void);
extern const uint32_t board_cpu_hz;
extern const uint32_t board_heap_bytes;  /* optional: main.c has a weak one equal to FRL_HEAP_BYTES */
#endif

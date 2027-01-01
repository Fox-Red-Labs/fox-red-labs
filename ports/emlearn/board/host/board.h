/* board.h on a computer, for host/host_test.py: the link is stdin and stdout, the "stack" is a painted array, cycles are not counted. */
#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
static uint8_t board_stack[1024];
#define BOARD_STACK_TOP (board_stack + sizeof board_stack)
#define BOARD_CPU_HZ 1000000u
static inline uint32_t board_cyc_now(void) { return 0; }
static inline uint32_t board_cyc_since(uint32_t t0) { return t0; }
static inline uint8_t *board_sp(void) { return BOARD_STACK_TOP; }
static inline void board_init(void) {}
static inline uint8_t board_getc(void) { int c = getchar(); if (c == EOF) exit(0); return (uint8_t)c; }
static inline void board_putc(uint8_t b) { putchar(b); fflush(stdout); }
#endif

/* board.h on a computer, for host_test.py: the console is stdin and stdout, the cycle counter is the monotonic clock times FRL_HZ.
 * -DFRL_REPORT_HZ=n sets the clock the board claims: a claim that differs from FRL_HZ must fail the script's clock check. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "board.h"

#define FRL_HZ 100000000ull
#ifndef FRL_REPORT_HZ
#define FRL_REPORT_HZ FRL_HZ
#endif
const uint32_t board_cpu_hz = FRL_REPORT_HZ;
static int leds[3];
static uint64_t ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec; }
void board_init(void) {}
void board_putc(int c) { putchar(c); fflush(stdout); }
int board_getc(void) { int c = getchar(); if (c == EOF) exit(0); return c; }
uint32_t board_ms(void) { return (uint32_t)(ns() / 1000000ull); }
uint32_t board_cycles(void) { static uint32_t calls; return (uint32_t)(ns() * (FRL_HZ / 1000000ull) / 1000ull) + calls++; }   /* two calls in the same clock tick still differ */
void board_led(int which, int on) { leds[which] = on; }
int board_led_get(int which) { return leds[which]; }
void board_reset(void) { exit(0); }

/* The native-path application: four drivers, eight checks, one summary line "NP DONE n of n". The same file in every step (README: NATIVE.md).
   Nothing here names ST or TI: it calls the drivers in drv.h and the platform's three functions. */
#include <string.h>
#include "drv.h"

static unsigned pass, total;
static void put_uint(char *d, unsigned v) { d[0] = (char)('0' + (v / 10) % 10); d[1] = (char)('0' + v % 10); }
static void say(const char *s) { log_write(s, (uint16_t)strlen(s)); }
static void check(unsigned n, const char *name, int ok, unsigned a) {
  char b[64]; unsigned i = 0;
  b[i++] = 'N'; b[i++] = 'P'; b[i++] = ' '; put_uint(b + i, n); i += 2; b[i++] = ' ';
  for (const char *p = name; *p && i < 40; p++) b[i++] = *p;
  b[i++] = ' '; const char *r = ok ? "PASS" : "FAIL"; for (; *r; r++) b[i++] = *r;
  b[i++] = ' '; put_uint(b + i, a / 100); i += 2; put_uint(b + i, a); i += 2; b[i++] = '\r'; b[i++] = '\n'; b[i] = 0;
  say(b); total++; if (ok) pass++;
}

int main(void) {
  plat_init();
  log_init(); gpio_init(); timer_init(); spi_init();
  for (;;) {
    pass = total = 0;
    /* PA0 is an open-drain pin on this board: it only pulls low, and LED1 pulls it high, slowly. A read in the same microsecond as the write saw 0 on the
       layer's build (board run 2026-12-11, all 3 runs), so each read waits 1 ms. */
    gpio_write(1); plat_delay_ms(1); check(1, "gpio_high", gpio_read() == 1, 0);
    gpio_write(0); plat_delay_ms(1); check(2, "gpio_low", gpio_read() == 0, 0);
    gpio_toggle(); plat_delay_ms(1); check(3, "gpio_toggle", gpio_read() == 1, 0);
    gpio_write(0);

    uint32_t t0 = timer_ticks();
    timer_start(); plat_delay_ms(100); timer_stop();
    uint32_t n = timer_ticks() - t0;                               /* 1 kHz for 100 to 101 ms */
    check(4, "timer_100ms", n >= 94 && n <= 106, n);
    uint32_t t1 = timer_ticks(); plat_delay_ms(20);
    check(5, "timer_stops", timer_ticks() == t1, timer_ticks() - t1);

    static const uint8_t p1[8] = { 0xA5, 0x5A, 0x00, 0xFF, 0x01, 0x80, 0x3C, 0xC3 }, p2[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    uint8_t r1[8] = { 0 }, r2[8] = { 0 };
    int s1 = spi_exchange(p1, r1, 8), s2 = spi_exchange(p2, r2, 8);
    check(6, "spi_loop_a", s1 == 0 && memcmp(p1, r1, 8) == 0, r1[0]);
    check(7, "spi_loop_b", s2 == 0 && memcmp(p2, r2, 8) == 0, r2[7]);

    uint32_t before = log_total();
    int w = log_write("NP log accounting 0123456789\r\n", 30);
    check(8, "log_counts_bytes", w == 0 && log_total() - before == 30, log_total() - before);

    char e[24] = "NP DONE 00 of 00\r\n"; put_uint(e + 8, pass); put_uint(e + 14, total); say(e);
    plat_delay_ms(2000);
  }
}

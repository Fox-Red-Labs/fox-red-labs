/* STM32 HAL on MSPM0: the parts only the two small boards (LP-MSPM0L1306, LP-MSPM0C1104) need. Built when FR_SMALL is set (build.sh). See SIZES.md.
   - a small printf, puts, putchar, sprintf and snprintf that replace TI's C library versions: the library's printf pulls in a 2 kB heap and its host
     I/O buffers (3.2 kB of RAM on the L1306, and it does not link at all in the C1104's 1 kB). Build with -DFR_LIBC_PRINTF to keep the library's.
   - I2C and SPI calls that return HAL_ERROR: neither is routed on the small boards. */
#include "stm32_hal_mspm0.h"
#include <stdarg.h>
#include <stdio.h>

#ifndef FR_LIBC_PRINTF
extern int __io_putchar(int ch) __attribute__((weak));
typedef struct { char *buf; size_t cap, n; } fr_sink;
static char fr_stream;
static void emit(fr_sink *s, char c) {
  if (s) { if (s->n + 1 < s->cap) s->buf[s->n] = c; s->n++; }
  else if (__io_putchar) __io_putchar((unsigned char)c);
  else fputc((unsigned char)c, (FILE *)&fr_stream);   /* the layer's own fputc (stm32_hal_mspm0.c) sends it to the console. A non-NULL stream (Codex finding 24) that is not `stdout`: stdout pulls libc's 240-byte file table into the C1104's 1 kB RAM and the self-test no longer links */
}
static int fmt(fr_sink *s, const char *f, va_list ap) {
  int total = 0;
  for (; *f; f++) {
    if (*f != '%') { emit(s, *f); total++; continue; }
    f++;
    int zero = 0, left = 0, width = 0, lng = 0;
    for (;; f++) { if (*f == '0') zero = 1; else if (*f == '-') left = 1; else break; }
    while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
    if (*f == 'l') { lng = 1; f++; }
    char tmp[12]; const char *p = tmp; int len = 0, neg = 0; uint32_t v;
    switch (*f) {
      case 'd': case 'i': { int32_t x = va_arg(ap, int32_t); neg = x < 0; v = neg ? (uint32_t)(-(x + 1)) + 1u : (uint32_t)x; goto num10; }
      case 'u': v = va_arg(ap, uint32_t); neg = 0;
      num10: { char *q = tmp + sizeof tmp; do { *--q = (char)('0' + v % 10u); v /= 10u; } while (v); p = q; len = (int)(tmp + sizeof tmp - q); break; }
      case 'x': case 'X': { v = va_arg(ap, uint32_t); char *q = tmp + sizeof tmp; do { uint32_t d = v & 15u; *--q = (char)(d < 10 ? '0' + d : (*f == 'x' ? 'a' : 'A') + d - 10); v >>= 4; } while (v); p = q; len = (int)(tmp + sizeof tmp - q); break; }
      case 'c': tmp[0] = (char)va_arg(ap, int); p = tmp; len = 1; break;
      case 's': p = va_arg(ap, const char *); if (!p) p = "(null)"; for (len = 0; p[len]; len++) { } break;
      case '%': emit(s, '%'); total++; continue;
      default: emit(s, '%'); emit(s, *f); total += 2; if (!*f) return total; continue;
    }
    (void)lng;
    int pad = width - len - neg;
    if (!left && !zero) while (pad-- > 0) { emit(s, ' '); total++; }
    if (neg) { emit(s, '-'); total++; }
    if (!left && zero) while (pad-- > 0) { emit(s, '0'); total++; }
    for (int i = 0; i < len; i++) { emit(s, p[i]); total++; }
    if (left) while (pad-- > 0) { emit(s, ' '); total++; }
  }
  return total;
}
int printf(const char *f, ...) { va_list ap; va_start(ap, f); int n = fmt(0, f, ap); va_end(ap); return n; }
int vprintf(const char *f, va_list ap) { return fmt(0, f, ap); }
int puts(const char *s) { while (*s) emit(0, *s++); emit(0, '\n'); return 1; }
int putchar(int c) { emit(0, (char)c); return c; }
int vsnprintf(char *b, size_t n, const char *f, va_list ap) { fr_sink s = { b, n, 0 }; int r = fmt(&s, f, ap); if (n) b[s.n < n ? s.n : n - 1] = 0; return r; }
int snprintf(char *b, size_t n, const char *f, ...) { va_list ap; va_start(ap, f); int r = vsnprintf(b, n, f, ap); va_end(ap); return r; }
int sprintf(char *b, const char *f, ...) { va_list ap; va_start(ap, f); int r = vsnprintf(b, 0x7FFFFFFFu, f, ap); va_end(ap); return r; }
#endif /* FR_LIBC_PRINTF */

/* I2C and SPI are not routed on the small boards: Init says so, nothing else can then be called with success */
HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_I2C_DeInit(I2C_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t to) { (void)h; (void)a; (void)d; (void)n; (void)to; return HAL_ERROR; }
HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t to) { (void)h; (void)a; (void)d; (void)n; (void)to; return HAL_ERROR; }
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_SPI_DeInit(SPI_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) { (void)h; (void)d; (void)n; (void)to; return HAL_ERROR; }
HAL_StatusTypeDef HAL_SPI_Receive(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) { (void)h; (void)d; (void)n; (void)to; return HAL_ERROR; }
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n, uint32_t to) { (void)h; (void)tx; (void)rx; (void)n; (void)to; return HAL_ERROR; }

#include "stm32_hal_lptim.inc"

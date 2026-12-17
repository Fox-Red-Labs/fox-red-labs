/* Small printf for Mbed TLS's self-tests: %s %c %d %i %u %x %X %p, a zero-fill width, and the l, z and h length marks. TI's C library prints no digits for %u and %08x on this chip, and the full printf costs flash. */
#include <stdarg.h>
#include <stdint.h>
#include <stddef.h>
#include "board.h"

static void putn(uint32_t v, unsigned base, int upper, int width, int zero, int neg)
{
    char b[12]; int n = 0; const char *d = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    do { b[n++] = d[v % base]; v /= base; } while (v);
    if (neg) { if (zero) { board_putc('-'); width--; } else b[n++] = '-'; }
    for (int i = n; i < width; i++) board_putc(zero ? '0' : ' ');
    if (neg && !zero) { /* sign was appended last, prints first */ }
    while (n) board_putc((uint8_t) b[--n]);
}

int frl_printf(const char *f, ...)
{
    va_list ap; va_start(ap, f);
    while (*f) {
        char c = *f++;
        if (c == '\n') { board_putc('\r'); board_putc('\n'); continue; }
        if (c != '%') { board_putc((uint8_t) c); continue; }
        int zero = 0, width = 0;
        if (*f == '0') { zero = 1; f++; }
        while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        while (*f == 'l' || *f == 'z' || *f == 'h') f++;
        c = *f++;
        switch (c) {
        case 's': { const char *s = va_arg(ap, const char *); if (!s) s = "(null)"; while (*s) board_putc((uint8_t) *s++); break; }
        case 'c': board_putc((uint8_t) va_arg(ap, int)); break;
        case 'd': case 'i': { int v = va_arg(ap, int); putn(v < 0 ? (uint32_t) (-(int64_t) v) : (uint32_t) v, 10, 0, width, zero, v < 0); break; }
        case 'u': putn(va_arg(ap, unsigned), 10, 0, width, zero, 0); break;
        case 'x': putn(va_arg(ap, unsigned), 16, 0, width, zero, 0); break;
        case 'X': putn(va_arg(ap, unsigned), 16, 1, width, zero, 0); break;
        case 'p': board_putc('0'); board_putc('x'); putn((uint32_t) va_arg(ap, void *), 16, 0, 8, 1, 0); break;
        case '%': board_putc('%'); break;
        case 0: va_end(ap); return 0;
        default: board_putc('%'); board_putc((uint8_t) c); break;
        }
    }
    va_end(ap);
    return 0;
}

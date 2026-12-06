/* Small replacements for the three C library parts that cost the most flash here: vsnprintf (TI's __TI_printfi is 4.6 kB),
 * strtod (1.2 kB) and strtoll (0.5 kB). They cover what PikaPython's kernel and the board layer ask for, nothing more:
 * %d %i %u %x %X %c %s %p %f (with optional 0, width and .precision), an optional l/ll/h prefix (ignored; ints print as 32 bits).
 * strtod reads sign, digits, one '.', and an optional e/E exponent. */
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

static int put(char *b, size_t n, size_t *w, char c) { if (*w + 1 < n) b[*w] = c; (*w)++; return 1; }
static void putn(char *b, size_t n, size_t *w, uint32_t v, unsigned base, int upper, int width, char pad)
{
    char t[12]; int i = 0;
    do { unsigned d = v % base; t[i++] = (char)(d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10); v /= base; } while (v);
    for (int k = i; k < width; k++) put(b, n, w, pad);
    while (i) put(b, n, w, t[--i]);
}

int pika_platform_vsnprintf(char *b, size_t n, const char *f, va_list ap)
{
    size_t w = 0;
    for (; *f; f++) {
        if (*f != '%') { put(b, n, &w, *f); continue; }
        f++;
        char pad = ' '; int width = 0, prec = -1;
        if (*f == '0') { pad = '0'; f++; }
        while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
        if (*f == '.') { f++; prec = 0; while (*f >= '0' && *f <= '9') prec = prec * 10 + (*f++ - '0'); }
        while (*f == 'l' || *f == 'h' || *f == 'z') f++;
        switch (*f) {
        case 'd': case 'i': { int v = va_arg(ap, int); uint32_t u = (uint32_t)v; if (v < 0) { put(b, n, &w, '-'); u = -u; if (width) width--; } putn(b, n, &w, u, 10, 0, width, pad); break; }
        case 'u': putn(b, n, &w, va_arg(ap, unsigned), 10, 0, width, pad); break;
        case 'x': putn(b, n, &w, va_arg(ap, unsigned), 16, 0, width, pad); break;
        case 'X': putn(b, n, &w, va_arg(ap, unsigned), 16, 1, width, pad); break;
        case 'p': put(b, n, &w, '0'); put(b, n, &w, 'x'); putn(b, n, &w, (uint32_t)(uintptr_t)va_arg(ap, void *), 16, 0, 8, '0'); break;
        case 'c': put(b, n, &w, (char)va_arg(ap, int)); break;
        case 's': { const char *s = va_arg(ap, const char *); if (!s) s = "(null)"; int l = 0; while (s[l]) l++; for (int k = l; k < width; k++) put(b, n, &w, ' '); while (*s) put(b, n, &w, *s++); break; }
        case 'f': case 'g': {
            double v = va_arg(ap, double); if (prec < 0) prec = 6; if (prec > 9) prec = 9;
            if (v < 0) { put(b, n, &w, '-'); v = -v; }
            uint32_t ip = (uint32_t)v; double fr = v - ip; double sc = 0.5; for (int k = 0; k < prec; k++) sc /= 10;
            fr += sc; if (fr >= 1.0) { ip++; fr -= 1.0; }
            putn(b, n, &w, ip, 10, 0, 0, ' ');
            if (prec) { put(b, n, &w, '.'); for (int k = 0; k < prec; k++) { fr *= 10; int d = (int)fr; put(b, n, &w, (char)('0' + d)); fr -= d; } }
            break; }
        case '%': put(b, n, &w, '%'); break;
        case 0: f--; break;
        default: put(b, n, &w, '%'); put(b, n, &w, *f); break;
        }
    }
    if (n) b[w < n ? w : n - 1] = 0;
    return (int)w;
}

long long strtoll(const char *s, char **end, int base)
{
    const char *p = s; int neg = 0; unsigned long long v = 0;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { base = 16; p += 2; }
    else if (base == 0 && p[0] == '0' && (p[1] == 'b' || p[1] == 'B')) { base = 2; p += 2; }
    else if (base == 0 && p[0] == '0' && p[1] >= '0' && p[1] <= '9') base = 8;
    else if (base == 0) base = 10;
    for (;; p++) {
        int d = (*p >= '0' && *p <= '9') ? *p - '0' : (*p >= 'a' && *p <= 'z') ? *p - 'a' + 10 : (*p >= 'A' && *p <= 'Z') ? *p - 'A' + 10 : 99;
        if (d >= base) break;
        v = v * base + d;
    }
    if (end) *end = (char *)p;
    return neg ? -(long long)v : (long long)v;
}

double strtod(const char *s, char **end)
{
    const char *p = s; int neg = 0; double v = 0, sc = 1;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
    while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
    if (*p == '.') { p++; while (*p >= '0' && *p <= '9') { v = v * 10 + (*p++ - '0'); sc *= 10; } }
    if (*p == 'e' || *p == 'E') {
        const char *q = p + 1; int eneg = 0, e = 0;
        if (*q == '-') { eneg = 1; q++; } else if (*q == '+') q++;
        if (*q >= '0' && *q <= '9') { while (*q >= '0' && *q <= '9') e = e * 10 + (*q++ - '0'); p = q; while (e-- > 0) { if (eneg) sc *= 10; else v *= 10; } }
    }
    if (end) *end = (char *)p;
    v /= sc;
    return neg ? -v : v;
}

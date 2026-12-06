/* Fox Red Labs: the same algorithms as modules/*.wat, in C, compiled at the same optimisation level as the interpreter.
 * They give the "native" column: what this core does with the function when no interpreter is in the way. */
#include <stdint.h>
#include <math.h>
#include "native.h"

static uint8_t mem[65536] __attribute__((aligned(8)));

int32_t nat_fib(int32_t n) { return n < 2 ? n : nat_fib(n - 1) + nat_fib(n - 2); }

int32_t nat_bench(int32_t n)
{
    uint32_t acc = 0x1234, x = 1;
    for (uint32_t i = 0; i < (uint32_t)n; i++) {
        x = x * 1664525u + 1013904223u;
        uint32_t t = acc ^ x;
        acc = ((t << 5) | (t >> 27)) + (x >> 3);
        acc += x & i;
    }
    return (int32_t)acc;
}

int32_t nat_sort(int32_t n)
{
    uint32_t *a = (uint32_t *)mem, x = 12345;
    for (int32_t i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; a[i] = x >> 8; }
    for (int32_t i = 1; i < n; i++) {
        uint32_t v = a[i]; int32_t j = i;
        while (j && a[j - 1] > v) { a[j] = a[j - 1]; j--; }
        a[j] = v;
    }
    uint32_t s = 0;
    for (int32_t i = 0; i < n; i++) { if (i && a[i - 1] > a[i]) return -1; s += a[i] * (uint32_t)(i + 1); }
    return (int32_t)s;
}

int32_t nat_sieve(int32_t n)
{
    for (int32_t i = 0; i < n; i++) mem[i] = 0;
    int32_t c = 0;
    for (uint32_t i = 2; i < (uint32_t)n; i++)
        if (!mem[i]) { c++; for (uint32_t j = i * i; j < (uint32_t)n; j += i) mem[j] = 1; }
    return c;
}

int32_t nat_crc32(int32_t n)
{
    uint32_t x = 777, c = 0xffffffffu;
    for (int32_t i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; mem[i] = (uint8_t)(x >> 16); }
    for (int32_t i = 0; i < n; i++) {
        c ^= mem[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return (int32_t)(c ^ 0xffffffffu);
}

int32_t nat_basel(int32_t n)
{
    double s = 0;
    for (uint32_t i = 1; i <= (uint32_t)n; i++) { double d = (double)i; s += 1.0 / (d * d); }
    return (int32_t)floor(s * 1e9);
}

int32_t nat_gcd(int32_t a, int32_t b)
{
    uint32_t x = (uint32_t)a, y = (uint32_t)b;
    while (y) { uint32_t t = x % y; x = y; y = t; }
    return (int32_t)x;
}

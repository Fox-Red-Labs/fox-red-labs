/* Heap for the bytecode image: a first-fit allocator over a bitmap of 8-byte granules, with no per-block header.
 * pikaMalloc/pikaFree always pass the size to pika_user_malloc/pika_user_free, so nothing has to be stored with a block.
 * The C library's malloc costs 8 bytes of header per block plus rounding, about 25 percent of a heap this small.
 * The two size-less calls (pika_platform_malloc/free, used by printf and strdup) keep an 8-byte header holding the size. */
#include <stdint.h>
#include <string.h>
#include "PikaPlatform.h"

#ifndef HEAP_BYTES
#define HEAP_BYTES 2000
#endif
#define GRAN 8u
#define NGR (HEAP_BYTES / GRAN)
static uint8_t heap[NGR * GRAN] __attribute__((aligned(8)));
static uint8_t used[(NGR + 7) / 8];

static int bit(unsigned i) { return (used[i >> 3] >> (i & 7)) & 1; }
static void setbit(unsigned i, int v) { if (v) used[i >> 3] |= (uint8_t)(1u << (i & 7)); else used[i >> 3] &= (uint8_t)~(1u << (i & 7)); }

#ifdef HEAP_TRACE
/* measurement aid (HEAP_TRACE=1): the sizes of the live blocks at the moment of the largest heap use */
#define TR 40
static struct { void *p; uint16_t n; } live[TR];
uint16_t heap_peak_sizes[TR]; unsigned heap_peak_used;
static unsigned used_now;
static void tr_alloc(void *p, unsigned n)
{
    used_now += n;
    for (int i = 0; i < TR; i++) if (!live[i].p) { live[i].p = p; live[i].n = (uint16_t)n; break; }
    if (used_now > heap_peak_used) { heap_peak_used = used_now; for (int i = 0; i < TR; i++) heap_peak_sizes[i] = live[i].p ? live[i].n : 0; }
}
static void tr_free(void *p, unsigned n)
{
    used_now -= n;
    for (int i = 0; i < TR; i++) if (live[i].p == p) { live[i].p = 0; break; }
}
#endif
void *pika_user_malloc(size_t size)
{
    unsigned n = (unsigned)((size + GRAN - 1) / GRAN), run = 0;
    if (n == 0) n = 1;
    for (unsigned i = 0; i < NGR; i++) {
        run = bit(i) ? 0 : run + 1;
        if (run == n) {
            unsigned s = i + 1 - n;
            for (unsigned k = s; k <= i; k++) setbit(k, 1);
#ifdef HEAP_TRACE
            tr_alloc(heap + s * GRAN, n * GRAN);
#endif
            return heap + s * GRAN;
        }
    }
    return NULL;
}
void pika_user_free(void *p, size_t size)
{
    unsigned s = (unsigned)(((uint8_t *)p - heap) / GRAN), n = (unsigned)((size + GRAN - 1) / GRAN);
    if (n == 0) n = 1;
    for (unsigned k = s; k < s + n; k++) setbit(k, 0);
#ifdef HEAP_TRACE
    tr_free(p, n * GRAN);
#endif
}
void *pika_platform_malloc(size_t size)
{
    uint32_t *h = (uint32_t *)pika_user_malloc(size + GRAN);
    if (!h) return NULL;
    h[0] = (uint32_t)(size + GRAN);
    return (uint8_t *)h + GRAN;
}
void pika_platform_free(void *p)
{
    if (!p) return;
    uint32_t *h = (uint32_t *)((uint8_t *)p - GRAN);
    pika_user_free(h, h[0]);
}
void *pika_platform_realloc(void *p, size_t size)
{
    void *q = pika_platform_malloc(size);
    if (q && p) { uint32_t *h = (uint32_t *)((uint8_t *)p - GRAN); size_t o = h[0] - GRAN; memcpy(q, p, o < size ? o : size); pika_platform_free(p); }
    return q;
}

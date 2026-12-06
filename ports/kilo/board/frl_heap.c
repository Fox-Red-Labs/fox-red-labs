/* A small first-fit allocator over one static array: Berry's allocator hooks (BE_EXPLICIT_MALLOC, FREE, REALLOC in berry_conf.h)
   point here. Blocks have an 8-byte header, 8-byte alignment, an address-ordered free list that merges neighbours on free. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "frl_heap.h"

#ifndef FRL_HEAP_BYTES
#define FRL_HEAP_BYTES 16384
#endif
typedef struct blk { uint32_t size; uint32_t next; } blk;   /* size of the whole block including the header; next = offset of the next free block + 1 (0 ends) */
static uint8_t gHeap[FRL_HEAP_BYTES] __attribute__((aligned(8)));
static uint32_t gFree;            /* offset + 1 of the first free block, 0 = none */
static uint32_t gInit, gMinFree = 0xFFFFFFFFu, gUsed, gFails, gLastFail;
#define B(o) ((blk *) (gHeap + (o) - 1))
#define OFF(p) ((uint32_t) ((uint8_t *) (p) - gHeap) + 1)

static void init(void)
{
    gInit = 1; gFree = 1; B(1)->size = FRL_HEAP_BYTES; B(1)->next = 0; gUsed = 0; gMinFree = FRL_HEAP_BYTES;
}

/* Start over with an empty heap (Kilo's exit path: everything the editor held is dropped). */
void frl_heap_reset(void) { init(); }

void *frl_malloc(size_t n)
{
    if (!gInit) init();
    if (n == 0) n = 1;
    if (n > FRL_HEAP_BYTES) { gFails++; gLastFail = (uint32_t) n; return 0; }
    uint32_t need = ((uint32_t) n + 7u + 8u) & ~7u;
    uint32_t prev = 0, cur = gFree;
    while (cur) {
        blk *b = B(cur);
        if (b->size >= need) {
            if (b->size - need >= 16) {                     /* split: keep the tail free */
                uint32_t t = cur + need; blk *tb = B(t);
                tb->size = b->size - need; tb->next = b->next; b->size = need;
                if (prev) B(prev)->next = t; else gFree = t;
            } else {
                if (prev) B(prev)->next = b->next; else gFree = b->next;
            }
            gUsed += b->size;
            if (FRL_HEAP_BYTES - gUsed < gMinFree) gMinFree = FRL_HEAP_BYTES - gUsed;
            return (uint8_t *) b + 8;
        }
        prev = cur; cur = b->next;
    }
    gFails++; gLastFail = (uint32_t) n;
    return 0;
}

void frl_free(void *p)
{
    if (!p) return;
    blk *b = (blk *) ((uint8_t *) p - 8); uint32_t o = OFF(b);
    gUsed -= b->size;
    uint32_t prev = 0, cur = gFree;
    while (cur && cur < o) { prev = cur; cur = B(cur)->next; }
    b->next = cur;
    if (prev) B(prev)->next = o; else gFree = o;
    if (cur && o + b->size == cur) { b->size += B(cur)->size; b->next = B(cur)->next; }          /* merge with the next */
    if (prev && prev + B(prev)->size == o) { B(prev)->size += b->size; B(prev)->next = b->next; } /* merge with the previous */
}

void *frl_realloc(void *p, size_t n)
{
    if (!p) return frl_malloc(n);
    if (n == 0) { frl_free(p); return 0; }
    blk *b = (blk *) ((uint8_t *) p - 8);
    size_t have = b->size - 8;
    if (n <= have) return p;
    /* grow in place into the free block that follows this one, when there is one (Kilo's redraw buffer and row table grow a little at a time) */
    {
        uint32_t o = OFF(b), end = o + b->size, prev = 0, cur = gFree;
        while (cur && cur < end) { prev = cur; cur = B(cur)->next; }
        uint32_t need = ((uint32_t) n + 7u + 8u) & ~7u;
        if (cur == end && b->size + B(cur)->size >= need) {
            uint32_t avail = b->size + B(cur)->size, cnext = B(cur)->next;
            if (avail - need >= 16) {
                uint32_t t = o + need; blk *tb = B(t);
                tb->size = avail - need; tb->next = cnext;
                if (prev) B(prev)->next = t; else gFree = t;
                gUsed += need - b->size; b->size = need;
            } else {
                if (prev) B(prev)->next = cnext; else gFree = cnext;
                gUsed += avail - b->size; b->size = avail;
            }
            if (FRL_HEAP_BYTES - gUsed < gMinFree) gMinFree = FRL_HEAP_BYTES - gUsed;
            return p;
        }
    }
    void *q = frl_malloc(n);
    if (!q) return 0;
    memcpy(q, p, have);
    frl_free(p);
    return q;
}

unsigned frl_block_size(void *p) { return p ? ((blk *) ((uint8_t *) p - 8))->size - 8 : 0; }

void frl_heap_stats(frl_heap_info *s)
{
    if (!gInit) init();
    s->total = FRL_HEAP_BYTES; s->used = gUsed; s->largest = 0; s->free_total = 0; s->min_free = gMinFree; s->fails = gFails; s->last_fail = gLastFail;
    for (uint32_t c = gFree; c; c = B(c)->next) { uint32_t sz = B(c)->size; s->free_total += sz; if (sz - 8 > s->largest) s->largest = sz - 8; }
}

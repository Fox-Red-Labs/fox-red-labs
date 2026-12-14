#include <string.h>
#include "meter_heap.h"
/* First fit with a 8-byte header and merging of neighbours; blocks are 8-byte aligned. */
typedef struct blk { uint32_t size; uint32_t used; } blk_t;       /* size includes the header */
static uint64_t arena_[METER_HEAP_BYTES / 8];
static uint32_t inuse, peak, fails, ready;
#define A ((uint8_t *)arena_)
static void init(void) { blk_t *b = (blk_t *)A; b->size = METER_HEAP_BYTES; b->used = 0; ready = 1; }
void *meter_malloc(size_t n) {
  if (!ready) init();
  uint32_t need = (uint32_t)((n + 7u) & ~7u) + sizeof(blk_t);
  for (uint32_t o = 0; o < METER_HEAP_BYTES;) {
    blk_t *b = (blk_t *)(A + o);
    if (!b->used && b->size >= need) {
      if (b->size >= need + 16) { blk_t *r = (blk_t *)(A + o + need); r->size = b->size - need; r->used = 0; b->size = need; }
      b->used = 1; inuse += b->size; if (inuse > peak) peak = inuse; return (uint8_t *)b + sizeof(blk_t);
    }
    o += b->size;
  }
  fails++; return NULL;
}
void meter_free(void *p) {
  if (!p) return;
  blk_t *b = (blk_t *)((uint8_t *)p - sizeof(blk_t)); b->used = 0; inuse -= b->size;
  for (uint32_t o = 0; o < METER_HEAP_BYTES;) {                      /* merge free neighbours */
    blk_t *x = (blk_t *)(A + o);
    if (!x->used && o + x->size < METER_HEAP_BYTES) { blk_t *y = (blk_t *)(A + o + x->size); if (!y->used) { x->size += y->size; continue; } }
    o += x->size;
  }
}
void *meter_calloc(size_t n, size_t sz) { void *p = meter_malloc(n * sz); if (p) memset(p, 0, n * sz); return p; }
void *meter_realloc(void *p, size_t n) {
  if (!p) return meter_malloc(n);
  blk_t *b = (blk_t *)((uint8_t *)p - sizeof(blk_t)); uint32_t have = b->size - sizeof(blk_t);
  if (n <= have) return p;
  void *q = meter_malloc(n); if (!q) return NULL; memcpy(q, p, have); meter_free(p); return q;
}
uint32_t meter_heap_peak(void) { return peak; }
uint32_t meter_heap_fails(void) { return fails; }

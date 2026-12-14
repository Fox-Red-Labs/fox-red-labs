/* The stack allocates its objects and value buffers with gxmalloc and friends. A target has no use for an unbounded libc
 * heap, so these four go to a fixed arena of METER_HEAP_BYTES. Force-included in every source of the meter build. */
#ifndef METER_HEAP_H
#define METER_HEAP_H
#include <stddef.h>
#include <stdint.h>
#ifndef METER_HEAP_BYTES
#define METER_HEAP_BYTES 6144u
#endif
void *meter_malloc(size_t n);
void  meter_free(void *p);
void *meter_calloc(size_t n, size_t sz);
void *meter_realloc(void *p, size_t n);
uint32_t meter_heap_peak(void);     /* highest bytes in use so far */
uint32_t meter_heap_fails(void);    /* allocations refused */
#define gxmalloc meter_malloc
#define gxfree meter_free
#define gxcalloc meter_calloc
#define gxrealloc meter_realloc
#endif

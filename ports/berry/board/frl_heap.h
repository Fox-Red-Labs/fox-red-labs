#ifndef FRL_HEAP_H
#define FRL_HEAP_H
#include <stdint.h>
typedef struct { uint32_t total, used, free_total, largest, min_free, fails, last_fail; } frl_heap_info;
void frl_heap_stats(frl_heap_info *s);
#endif

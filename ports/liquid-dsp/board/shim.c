// The one POSIX call liquid-dsp's memory.c needs that the chip's C library lacks; its memalign allocates memory that free() accepts.
#include <stdlib.h>
int posix_memalign(void** p, size_t align, size_t size) { *p = memalign(align, size); return *p ? 0 : 12; }

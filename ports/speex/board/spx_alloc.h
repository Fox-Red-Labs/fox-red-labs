// Force-included into every Speex source file (-include): routes Speex's allocator to a counting one, so the runner can report state sizes
// and the peak heap in use. The same header is used by the Mac reference build and the chip build.
#ifndef SPX_ALLOC_H
#define SPX_ALLOC_H
#include <stddef.h>
void *spxr_calloc(size_t n);
void *spxr_realloc(void *p, size_t n);
void spxr_free(void *p);
#define OVERRIDE_SPEEX_ALLOC
#define OVERRIDE_SPEEX_ALLOC_SCRATCH
#define OVERRIDE_SPEEX_REALLOC
#define OVERRIDE_SPEEX_FREE
#define OVERRIDE_SPEEX_FREE_SCRATCH
static inline void *speex_alloc(int size) { return spxr_calloc((size_t)size); }
static inline void *speex_alloc_scratch(int size) { return spxr_calloc((size_t)size); }
static inline void *speex_realloc(void *ptr, int size) { return spxr_realloc(ptr, (size_t)size); }
static inline void speex_free(void *ptr) { spxr_free(ptr); }
static inline void speex_free_scratch(void *ptr) { spxr_free(ptr); }
#endif

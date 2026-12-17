/* Shim: rnnoise v0.2 includes "os_support.h" (an Opus celt header) in vec.h / vec_neon.h on non-x86 builds,
   but the rnnoise tree does not ship it. Provide the two macros it uses. */
#ifndef OS_SUPPORT_SHIM_H
#define OS_SUPPORT_SHIM_H
#include <string.h>
#ifndef OPUS_CLEAR
#define OPUS_CLEAR(dst, n) (memset((dst), 0, (n)*sizeof(*(dst))))
#endif
#ifndef OPUS_COPY
#define OPUS_COPY(dst, src, n) (memcpy((dst), (src), (n)*sizeof(*(dst))))
#endif
#ifndef OPUS_MOVE
#define OPUS_MOVE(dst, src, n) (memmove((dst), (src), (n)*sizeof(*(dst))))
#endif
#endif

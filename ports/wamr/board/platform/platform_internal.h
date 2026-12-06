/* Fox Red Labs: WAMR platform layer for bare metal (no OS, no threads, no files), TI Arm Clang, one Cortex-R5F core.
 * Modelled on core/shared/platform/riot. Everything the interpreter does not use is a type only. */
#ifndef _PLATFORM_INTERNAL_H
#define _PLATFORM_INTERNAL_H

#include <inttypes.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stddef.h>
#include <ctype.h>
#include <limits.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifndef BH_PLATFORM_FRL_BAREMETAL
#define BH_PLATFORM_FRL_BAREMETAL
#endif

#define BH_APPLET_PRESERVED_STACK_SIZE (2 * BH_KB)
#define BH_THREAD_DEFAULT_PRIORITY 7

/* One thread, so none of these hold anything. */
typedef int korp_thread;
typedef int korp_tid;
typedef int korp_mutex;
typedef int korp_sem;
typedef struct { int dummy; } korp_rwlock;
typedef struct korp_cond { int dummy; } korp_cond;

typedef int os_file_handle;
typedef void *os_dir_stream;
typedef int os_raw_file_handle;

int os_printf(const char *format, ...);
int os_vprintf(const char *format, va_list ap);

static inline os_file_handle os_get_invalid_handle(void) { return -1; }
static inline int os_getpagesize(void) { return 1024; }

#endif

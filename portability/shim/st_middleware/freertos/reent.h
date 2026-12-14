/* Stand-in for newlib's <reent.h>. CubeMX writes configUSE_NEWLIB_REENTRANT 1 into FreeRTOSConfig.h when the project asks for it, and the kernel
 * then gives every task a `struct _reent` and points newlib's _impure_ptr at it on each switch. TI Arm Clang's C library is not newlib and keeps no
 * such per-task state, so the block is one word, the pointer is still switched (fr_rtos_glue.c defines it) and nothing reads it.
 * What is lost: per-task errno and strtok state. Last on the include path, so a real reent.h wins. */
#ifndef FR_REENT_STAND_IN_H
#define FR_REENT_STAND_IN_H
struct _reent { int fr_unused; };
extern struct _reent *_impure_ptr;
#define _REENT_INIT_PTR(p) ((void)(p))
static inline void _reclaim_reent(struct _reent *r) { (void)r; }
#endif

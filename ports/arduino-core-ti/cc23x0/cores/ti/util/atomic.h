/* <util/atomic.h>: ATOMIC_BLOCK(ATOMIC_RESTORESTATE | ATOMIC_FORCEON) and NONATOMIC_BLOCK on PRIMASK. */
#ifndef UTIL_ATOMIC_COMPAT_H
#define UTIL_ATOMIC_COMPAT_H
#include <stdint.h>
static inline uint32_t _core_irq_save(void) { uint32_t p; __asm volatile("mrs %0, primask\n cpsid i" : "=r"(p) :: "memory"); return p; }
static inline void _core_irq_restore(uint32_t p) { __asm volatile("msr primask, %0" :: "r"(p) : "memory"); }
static inline void _core_irq_on(uint32_t) { __asm volatile("cpsie i" ::: "memory"); }
#define ATOMIC_RESTORESTATE _core_irq_restore
#define ATOMIC_FORCEON      _core_irq_on
#define ATOMIC_BLOCK(restore) for (uint32_t _s = _core_irq_save(), _once = 1; _once; _once = 0, restore(_s))
#define NONATOMIC_RESTORESTATE _core_irq_restore
#define NONATOMIC_FORCEOFF     _core_irq_restore
#define NONATOMIC_BLOCK(restore) for (uint32_t _s = 0, _once = 1; _once; _once = 0)
#endif

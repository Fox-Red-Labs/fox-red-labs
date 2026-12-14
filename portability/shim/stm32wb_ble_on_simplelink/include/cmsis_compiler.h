/* Stand-in for ARM's CMSIS compiler header, enough for ST's WPAN middleware and sequencer on TI Arm Clang (Cortex-M0+ and M33). */
#ifndef FR_CMSIS_COMPILER_H
#define FR_CMSIS_COMPILER_H
#include <stdint.h>
#ifndef __ASM
#define __ASM            __asm
#endif
#ifndef __INLINE
#define __INLINE         inline
#endif
#ifndef __STATIC_INLINE
#define __STATIC_INLINE  static inline
#endif
#ifndef __STATIC_FORCEINLINE
#define __STATIC_FORCEINLINE static inline __attribute__((always_inline))
#endif
#ifndef __NO_RETURN
#define __NO_RETURN      __attribute__((__noreturn__))
#endif
#ifndef __USED
#define __USED           __attribute__((used))
#endif
#ifndef __WEAK
#define __WEAK           __attribute__((weak))
#endif
#ifndef __PACKED
#define __PACKED         __attribute__((packed, aligned(1)))
#endif
#ifndef __PACKED_STRUCT
#define __PACKED_STRUCT  struct __attribute__((packed, aligned(1)))
#endif
#ifndef __PACKED_UNION
#define __PACKED_UNION   union __attribute__((packed, aligned(1)))
#endif
#ifndef __ALIGNED
#define __ALIGNED(x)     __attribute__((aligned(x)))
#endif
#ifndef __NOP
#define __NOP()          __asm volatile ("nop")
#endif
#ifndef __WFI
#define __WFI()          __asm volatile ("wfi")
#endif
static inline uint32_t __get_PRIMASK(void) { uint32_t r; __asm volatile ("mrs %0, primask" : "=r"(r) :: "memory"); return r; }
static inline void __set_PRIMASK(uint32_t v) { __asm volatile ("msr primask, %0" :: "r"(v) : "memory"); }
static inline void __disable_irq(void) { __asm volatile ("cpsid i" ::: "memory"); }
static inline void __enable_irq(void) { __asm volatile ("cpsie i" ::: "memory"); }
static inline uint32_t __get_IPSR(void) { uint32_t r; __asm volatile ("mrs %0, ipsr" : "=r"(r)); return r; }
#endif

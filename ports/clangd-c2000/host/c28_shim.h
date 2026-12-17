/* Force-included by clangd / clang on a Mac so that C28x code parses. Editor use only: it is never part of a real build.
 * Not modelled: the 16-bit char (host char is 8 bits), so size and overflow findings about char are unreliable. */
#ifndef C28_SHIM_H
#define C28_SHIM_H
#define __TMS320C28XX__ 1   /* the TI headers skip their C++-only prototypes when this is set */
/* TI headers typedef uint8_t as a 16-bit type, as on the chip. Stop the Mac SDK from defining its own 8-bit ones first. */
#define _UINT8_T
#define _INT8_T
typedef unsigned short uint8_t;
typedef short int8_t;
#include <stdint.h>
#define __interrupt
#define __cregister
#define interrupt
#define __far
#define __attribute_ramfunc__
#define __SINPUF32
static inline uint16_t __disable_interrupts(void) { return 0; }
static inline uint16_t __enable_interrupts(void) { return 0; }
static inline float __sinpuf32(float x) { return x; }
static inline float __cospuf32(float x) { return x; }
static inline float __atan2puf32(float y, float x) { return y + x; }
static inline float __divf32(float a, float b) { return a / b; }
static inline float __sqrt(float a) { return a; }
#define __byte(p, i) (*(volatile uint16_t *)(p))
#define __byte_peripheral_32(p) (*(volatile uint32_t *)(p))
static inline float __fmax(float a, float b) { return a > b ? a : b; }
static inline float __fmin(float a, float b) { return a < b ? a : b; }
static inline int32_t __mpy_32(int16_t a, int16_t b) { return (int32_t)a * b; }
static inline void __nop(void) {}
#endif

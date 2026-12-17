/*
 * Cortex-M parameters of the TI AM13E230 (Arm Cortex-M33 with FPU, 4 priority
 * bits, 48 device interrupts). Written for this port; layout follows the
 * STM32U5xx file of ChibiOS 21.11.5 (Apache-2.0 header style).
 * Licensed under the Apache License, Version 2.0.
 */
#ifndef CMPARAMS_H
#define CMPARAMS_H

/* Cortex core model. */
#define CORTEX_MODEL            33

/* Floating Point unit presence. */
#define CORTEX_HAS_FPU          1

/* Number of bits in priority masks (__NVIC_PRIO_BITS in the SDK). */
#define CORTEX_PRIORITY_BITS    4U

/* Number of device interrupt vectors (UC4_INT_IRQn is 38, the last one,
   TMU_LVF_INT_IRQn, is 47), rounded to a multiple of 8. */
#define CORTEX_NUM_VECTORS      48

/* Number of MPU regions. */
#define CORTEX_MPU_REGIONS      8

/* Number of secure MPU regions. */
#define CORTEX_MPU_S_REGIONS    8

#if !defined(_FROM_ASM_)
/* The SDK's device header soc.h (core_cm33.h through it) must agree with the
   numbers above. */
#include <stdint.h>
#include "soc.h"

#if CORTEX_MODEL != __CORTEX_M
#error "CMSIS __CORTEX_M mismatch"
#endif

#if CORTEX_HAS_FPU != __FPU_PRESENT
#error "CMSIS __FPU_PRESENT mismatch"
#endif

#if CORTEX_PRIORITY_BITS != __NVIC_PRIO_BITS
#error "CMSIS __NVIC_PRIO_BITS mismatch"
#endif
#endif /* !defined(_FROM_ASM_) */

#endif /* CMPARAMS_H */

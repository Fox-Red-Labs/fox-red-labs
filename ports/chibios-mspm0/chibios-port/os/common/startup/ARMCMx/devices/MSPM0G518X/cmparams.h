/*
    ChibiOS port to the TI MSPM0G518x (Cortex-M0+). Written for this port.
    Licensed under the Apache License, Version 2.0; see hal_lld.h for the text.
*/
/**
 * @file    MSPM0G518X/cmparams.h
 * @brief   ARM Cortex-M0+ parameters for the MSPM0G518x.
 */
#ifndef CMPARAMS_H
#define CMPARAMS_H

/** @brief Cortex core model (0 is the ARMv6-M port, M0 and M0+). */
#define CORTEX_MODEL            0

/** @brief Floating Point unit presence. */
#define CORTEX_HAS_FPU          0

/** @brief Number of bits in priority masks (the M0+ has 2). */
#define CORTEX_PRIORITY_BITS    2U

/** @brief Number of interrupt vectors (UC0 is 9, DMA is 31; the first 16 system entries are not counted). */
#define CORTEX_NUM_VECTORS      32

#if !defined(_FROM_ASM_)
#include <stdint.h>
#include <ti/devices/msp/msp.h>

#if CORTEX_MODEL != __CORTEX_M
#error "CMSIS __CORTEX_M mismatch"
#endif
#if CORTEX_PRIORITY_BITS != __NVIC_PRIO_BITS
#error "CMSIS __NVIC_PRIO_BITS mismatch"
#endif
#endif /* !defined(_FROM_ASM_) */

#endif /* CMPARAMS_H */

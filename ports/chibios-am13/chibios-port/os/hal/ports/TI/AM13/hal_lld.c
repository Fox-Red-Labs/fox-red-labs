/*
    ChibiOS port to the TI AM13E230 (Cortex-M33). Written for this port.
    Licensed under the Apache License, Version 2.0 (the "License"); see
    hal_lld.h for the text.
*/

/**
 * @file    TI/AM13/hal_lld.c
 * @brief   AM13E230 HAL subsystem low level driver code.
 */

#include "hal.h"

#define AM13_ST_IRQ_PRIORITY_DEFAULT    8U

#if !defined(AM13_ST_IRQ_PRIORITY)
#define AM13_ST_IRQ_PRIORITY            AM13_ST_IRQ_PRIORITY_DEFAULT
#endif

/**
 * @brief   System tick handler.
 */
#if (OSAL_ST_MODE == OSAL_ST_MODE_PERIODIC) || defined(__DOXYGEN__)
OSAL_IRQ_HANDLER(SysTick_Handler) {

  OSAL_IRQ_PROLOGUE();

  osalSysLockFromISR();
  osalOsTimerHandlerI();
  osalSysUnlockFromISR();

  OSAL_IRQ_EPILOGUE();
}
#endif

/**
 * @brief   System tick initialization (called from stInit(), in halInit()).
 * @note    The SysTick interrupt stays pending-free until the kernel has been
 *          started: the application disables interrupts before halInit() and
 *          chSysInit() enables them.
 */
void st_lld_init(void) {

#if OSAL_ST_MODE == OSAL_ST_MODE_PERIODIC
  nvicSetSystemHandlerPriority(HANDLER_SYSTICK, AM13_ST_IRQ_PRIORITY);
  SysTick->LOAD = (AM13_CPUCLK_HZ / OSAL_ST_FREQUENCY) - 1U;
  SysTick->VAL  = 0U;
  SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |
                  SysTick_CTRL_TICKINT_Msk   |
                  SysTick_CTRL_ENABLE_Msk;
#endif
}

/**
 * @brief   Low level HAL driver initialization.
 */
void hal_lld_init(void) {

}

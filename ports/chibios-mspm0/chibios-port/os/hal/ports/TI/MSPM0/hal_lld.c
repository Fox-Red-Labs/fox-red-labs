/*
    ChibiOS port to the TI MSPM0G518x (Cortex-M0+). Written for this port.
    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

/**
 * @file    TI/MSPM0/hal_lld.c
 * @brief   MSPM0G518x HAL subsystem low level driver code.
 */
#include "hal.h"

#define MSPM0_ST_IRQ_PRIORITY_DEFAULT   1U
#if !defined(MSPM0_ST_IRQ_PRIORITY)
#define MSPM0_ST_IRQ_PRIORITY           MSPM0_ST_IRQ_PRIORITY_DEFAULT
#endif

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
 * @note    The application disables interrupts before halInit() and chSysInit() enables them.
 */
void st_lld_init(void) {
#if OSAL_ST_MODE == OSAL_ST_MODE_PERIODIC
  nvicSetSystemHandlerPriority(HANDLER_SYSTICK, MSPM0_ST_IRQ_PRIORITY);
  SysTick->LOAD = (MSPM0_CPUCLK_HZ / OSAL_ST_FREQUENCY) - 1U;
  SysTick->VAL  = 0U;
  SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |
                  SysTick_CTRL_TICKINT_Msk   |
                  SysTick_CTRL_ENABLE_Msk;
#endif
}

void hal_lld_init(void) {
}

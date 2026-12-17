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
 * @file    TI/MSPM0/hal_lld.h
 * @brief   MSPM0G518x HAL subsystem low level driver header.
 *
 * Clock tree, pin mux and peripheral power-up are done by the code SysConfig
 * writes (SYSCFG_DL_init), called by the application before halInit(). This
 * layer starts the system tick and exports the CPU clock to the drivers.
 */
#ifndef HAL_LLD_H
#define HAL_LLD_H

#include "nvic.h"
#include "hal_st_lld.h"

#define PLATFORM_NAME           "MSPM0G518x Cortex-M0+"

#if !defined(MSPM0G518X_MCUCONF)
#error "Using a wrong mcuconf.h file, MSPM0G518X_MCUCONF not defined"
#endif

/** @brief CPU clock, must match the SysConfig file (CPUCLK_FREQ in ti_msp_dl_config.h). */
#if !defined(MSPM0_CPUCLK_HZ) || defined(__DOXYGEN__)
#define MSPM0_CPUCLK_HZ                     80000000U
#endif

/** @brief Clock of the UART blocks (the SysConfig file gives ULPCLK, half of the CPU clock). */
#define MSPM0_UART_CLK                      (MSPM0_CPUCLK_HZ / 2U)

#define MSPM0_CLKPT_CPU                     0U
#define MSPM0_CLKPT_UART                    1U
#define hal_lld_get_clock_point(clkpt)                                      \
  (((clkpt) == MSPM0_CLKPT_CPU) ? (halfreq_t)MSPM0_CPUCLK_HZ :              \
   (((clkpt) == MSPM0_CLKPT_UART) ? (halfreq_t)MSPM0_UART_CLK : (halfreq_t)0U))

#if (OSAL_ST_MODE != OSAL_ST_MODE_PERIODIC) && (OSAL_ST_MODE != OSAL_ST_MODE_NONE)
#error "this port supports the periodic system tick (SysTick) only"
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void hal_lld_init(void);
#ifdef __cplusplus
}
#endif

#endif /* HAL_LLD_H */

/*
    ChibiOS port to the TI AM13E230 (Cortex-M33). Written for this port.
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
 * @file    TI/AM13/hal_lld.h
 * @brief   AM13E230 HAL subsystem low level driver header.
 *
 * Clock tree, pin mux and peripheral power-up are done by the code SysConfig
 * writes (SYSCFG_DL_init), called by the application before halInit(). This
 * layer starts the system tick and exports the CPU clock to the drivers.
 */

#ifndef HAL_LLD_H
#define HAL_LLD_H

#include "nvic.h"
#include "hal_st_lld.h"

/**
 * @brief   Platform name.
 */
#define PLATFORM_NAME           "AM13E230 Cortex-M33"

#if !defined(AM13E230_MCUCONF)
#error "Using a wrong mcuconf.h file, AM13E230_MCUCONF not defined"
#endif

/**
 * @name    Clock settings, must match the SysConfig file (sysctl.SYSPLL_Qdiv).
 * @{
 */
#if !defined(AM13_CPUCLK_HZ) || defined(__DOXYGEN__)
#define AM13_CPUCLK_HZ                      200000000U
#endif
/** @} */

/**
 * @brief   Clock of the UNICOMM blocks (the SysConfig file selects MCLK/2).
 */
#define AM13_UNICOMM_CLK                    (AM13_CPUCLK_HZ / 2U)

/** @name Clock points for halClockGetPointX(). @{ */
#define AM13_CLKPT_CPU                      0U
#define AM13_CLKPT_UNICOMM                  1U
#define hal_lld_get_clock_point(clkpt)                                      \
  (((clkpt) == AM13_CLKPT_CPU) ? (halfreq_t)AM13_CPUCLK_HZ :                \
   (((clkpt) == AM13_CLKPT_UNICOMM) ? (halfreq_t)AM13_UNICOMM_CLK : (halfreq_t)0U))
/** @} */

/* The system tick is a periodic SysTick, resolution CH_CFG_ST_FREQUENCY. */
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

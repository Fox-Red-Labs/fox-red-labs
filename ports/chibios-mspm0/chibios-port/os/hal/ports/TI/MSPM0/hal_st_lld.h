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
 * @file    TI/MSPM0/hal_st_lld.h
 * @brief   MSPM0G518x system tick driver header: the core's SysTick in
 *          periodic mode, so the free-running timer interface is not provided.
 */
#ifndef HAL_ST_LLD_H
#define HAL_ST_LLD_H

#ifdef __cplusplus
extern "C" {
#endif
  void st_lld_init(void);
#ifdef __cplusplus
}
#endif

#endif /* HAL_ST_LLD_H */

/*
    ChibiOS port to the TI AM13E230 (Cortex-M33). Written for this port.
    Licensed under the Apache License, Version 2.0; see hal_lld.h for the text.
*/

/**
 * @file    TI/AM13/hal_st_lld.h
 * @brief   AM13E230 system tick driver header. The tick is the core's
 *          SysTick in periodic mode, so the free-running timer interface
 *          (alarms) is not provided.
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

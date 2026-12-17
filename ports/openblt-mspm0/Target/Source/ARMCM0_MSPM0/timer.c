/************************************************************************************//**
* \file         Source/ARMCM0_MSPM0/timer.c
* \brief        Bootloader timer module source file.
* \ingroup      Target_ARMCM0_MSPM0
* \internal
*----------------------------------------------------------------------------------------
*                          C O P Y R I G H T
*----------------------------------------------------------------------------------------
*   Copyright (c) 2026  by Feaser    http://www.feaser.com    All rights reserved
*
*----------------------------------------------------------------------------------------
*                            L I C E N S E
*----------------------------------------------------------------------------------------
* This file is part of OpenBLT. OpenBLT is free software: you can redistribute it and/or
* modify it under the terms of the GNU General Public License as published by the Free
* Software Foundation, either version 3 of the License, or (at your option) any later
* version.
*
* OpenBLT is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
* without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
* PURPOSE. See the GNU General Public License for more details.
*
* You have received a copy of the GNU General Public License along with OpenBLT. It
* should be located in ".\Doc\license.html". If not, contact Feaser to obtain a copy.
*
* \endinternal
****************************************************************************************/


#include "boot.h"                                /* bootloader generic header          */
#include "ti_msp_dl_config.h"                    /* SysConfig output: device header and DriverLib */
#include "blt_info.h"

/* Polling millisecond timer on the Cortex-M0+ SysTick, counting CPU cycles (CPUCLK_FREQ). SysTick is 24 bits and wraps after 209 ms at 80 MHz, so the timer
 * is read at least that often: the main loop calls TimerGet() all the time, and the longest thing the bootloader does between two calls is a 512-byte block
 * write (about 10 ms). */

#define TIMER_CYCLES_PER_MS   (CPUCLK_FREQ / 1000u)

static blt_int32u millisecond_counter;           /* milliseconds since TimerInit()      */
static blt_int32u cycle_remainder;               /* cycles not yet turned into a ms     */
static blt_int32u last_value;                    /* SysTick value at the last update    */

void TimerInit(void)
{
  SysTick->LOAD = 0x00FFFFFFu;
  SysTick->VAL = 0u;
  SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
  millisecond_counter = 0;
  cycle_remainder = 0;
  last_value = SysTick->VAL & 0x00FFFFFFu;
} /*** end of TimerInit ***/

void TimerReset(void)
{
  /* back to the reset state of SysTick, so the user program starts it its own way */
  SysTick->CTRL = 0;
  SysTick->LOAD = 0;
  SysTick->VAL = 0;
  SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;
} /*** end of TimerReset ***/

void TimerUpdate(void)
{
  blt_int32u now = SysTick->VAL & 0x00FFFFFFu;
  blt_int32u delta = (last_value - now) & 0x00FFFFFFu;   /* SysTick counts down */

  last_value = now;
  cycle_remainder += delta;
  if (cycle_remainder >= TIMER_CYCLES_PER_MS)
  {
    millisecond_counter += cycle_remainder / TIMER_CYCLES_PER_MS;
    cycle_remainder %= TIMER_CYCLES_PER_MS;
  }
} /*** end of TimerUpdate ***/

blt_int32u TimerGet(void)
{
  /* updating the timer here allows this function to be called in a loop with timeout detection */
  TimerUpdate();
  return millisecond_counter;
} /*** end of TimerGet ***/

/** \brief CPU cycles since TimerInit(), for the statistics block. */
blt_int32u TimerGetCycles(void)
{
  TimerUpdate();
  return (millisecond_counter * TIMER_CYCLES_PER_MS) + cycle_remainder;
} /*** end of TimerGetCycles ***/

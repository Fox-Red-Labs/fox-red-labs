/************************************************************************************//**
* \file         Source/ARMCM0_MSPM0/cpu.c
* \brief        Bootloader cpu module source file.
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

/** \brief Pointer to the user program's reset vector. */
#define CPU_USER_PROGRAM_STARTADDR_PTR    ((blt_addr)(NvmGetUserProgBaseAddress() + 0x00000004))
/** \brief Address of the user program's vector table. */
#define CPU_USER_PROGRAM_VECTABLE_OFFSET  ((blt_int32u)NvmGetUserProgBaseAddress())

extern blt_int32u TimerGetCycles(void);

void CpuInit(void)
{
  /* the bootloader runs in polling mode, so disable the global interrupts */
  CpuIrqDisable();
  /* start a fresh statistics block */
  BLT_INFO->magic = 0;
  BLT_INFO->start_cyc = 0;
  BLT_INFO->erase_cyc = 0;
  BLT_INFO->erase_n = 0;
  BLT_INFO->prog_cyc = 0;
  BLT_INFO->prog_n = 0;
  BLT_INFO->ms_at_jump = 0;
} /*** end of CpuInit ***/

void CpuStartUserProgram(void)
{
  /* check if a user program is present by verifying the checksum */
  if (NvmVerifyChecksum() == BLT_FALSE)
  {
    /* not a valid user program so it cannot be started */
    return;
  }
#if (BOOT_COM_ENABLE > 0)
  /* release the communication interface */
  ComFree();
#endif
  /* let the last byte leave the UART before the user program takes it over */
  while ((!DL_UART_isTXFIFOEmpty(UART_0_INST)) || DL_UART_isBusy(UART_0_INST))
  {
    ;
  }
  /* complete the statistics block for the user program */
  BLT_INFO->ms_at_jump = TimerGet();
  BLT_INFO->start_cyc = TimerGetCycles();
  BLT_INFO->magic = BLT_INFO_MAGIC;
  /* reset the timer */
  TimerReset();
  /* remap the vector table to the user program's, load its stack pointer and call its reset handler */
  SCB->VTOR = CPU_USER_PROGRAM_VECTABLE_OFFSET;
  __DSB();
  __ISB();
  __set_MSP(*((blt_int32u *)CPU_USER_PROGRAM_VECTABLE_OFFSET));
  CpuIrqEnable();
  ((void (*)(void))(*((blt_addr *)CPU_USER_PROGRAM_STARTADDR_PTR)))();
} /*** end of CpuStartUserProgram ***/

void CpuMemCopy(blt_addr dest, blt_addr src, blt_int16u len)
{
  blt_int8u *from, *to;

  from = (blt_int8u *)src;
  to = (blt_int8u *)dest;
  while (len-- > 0)
  {
    *to++ = *from++;
    /* keep the watchdog happy */
    CopService();
  }
} /*** end of CpuMemCopy ***/

void CpuMemSet(blt_addr dest, blt_int8u value, blt_int16u len)
{
  blt_int8u *to;

  to = (blt_int8u *)dest;
  while (len-- > 0)
  {
    *to++ = value;
    /* keep the watchdog happy */
    CopService();
  }
} /*** end of CpuMemSet ***/

void CpuIrqDisable(void)
{
  __asm volatile ("cpsid i" : : : "memory");
} /*** end of CpuIrqDisable ***/

void CpuIrqEnable(void)
{
  __asm volatile ("cpsie i" : : : "memory");
} /*** end of CpuIrqEnable ***/

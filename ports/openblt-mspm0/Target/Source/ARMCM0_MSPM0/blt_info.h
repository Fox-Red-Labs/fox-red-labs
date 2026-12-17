/************************************************************************************//**
* \file         Source/ARMCM0_MSPM0/blt_info.h
* \brief        Block of statistics that the bootloader leaves in RAM for the user program.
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


#ifndef BLT_INFO_H
#define BLT_INFO_H

/* The last 64 bytes of the 32 kB RAM (0x20207FC0) are kept out of the linker's RAM range, in the bootloader and in the user program. The bootloader fills
 * this block while it runs and completes it just before it starts the user program, which can read it (and must clear magic once it has). Counts of CPU
 * cycles; the CPU runs at CPUCLK_FREQ (80 MHz). */
#define BLT_INFO_ADDR        (0x20207FC0u)
#define BLT_INFO_MAGIC       (0x424C5431u)       /* "BLT1" */

typedef struct
{
  unsigned int magic;        /* BLT_INFO_MAGIC once the bootloader has jumped to the user program */
  unsigned int start_cyc;    /* CPU cycles from the bootloader's timer start to the jump, including the backdoor wait */
  unsigned int erase_cyc;    /* CPU cycles spent in sector erase commands in this session */
  unsigned int erase_n;      /* sectors erased */
  unsigned int prog_cyc;     /* CPU cycles spent in 64-bit program commands in this session */
  unsigned int prog_n;       /* 64-bit words programmed */
  unsigned int ms_at_jump;   /* the millisecond timer at the jump */
  unsigned int reserved;
} tBltInfo;

#define BLT_INFO ((volatile tBltInfo *)BLT_INFO_ADDR)

#endif /* BLT_INFO_H */

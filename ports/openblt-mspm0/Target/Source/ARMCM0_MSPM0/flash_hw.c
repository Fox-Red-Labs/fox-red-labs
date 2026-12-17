/************************************************************************************//**
* \file         Source/ARMCM0_MSPM0/flash_hw.c
* \brief        Flash controller calls of the MSPM0G518x flash driver.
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
#include "flash_hw.h"
#include "blt_info.h"

/* The SDK's ...FromRAM calls run the command and the wait for it from a RAM function (section .TI.ramfunc, copied to RAM by the start-up code), so the core
 * never fetches from the flash bank while that bank is busy. The part has one 128 kB bank, so this is what makes the bootloader able to write the flash
 * it runs from. Interrupts are never enabled in the bootloader. The time of each command is counted with SysTick, which timer.c runs at the CPU clock. */

/** \brief Programs one 64-bit word (two 32-bit values); the controller generates the ECC bits. The address must be a multiple of 8. */
blt_bool FlashHwProgram64(blt_addr addr, blt_int32u *w)
{
  blt_int32u t0 = SysTick->VAL & 0x00FFFFFFu;
  blt_bool   result;

  if ((addr & 7u) != 0u)
  {
    return BLT_FALSE;
  }
  DL_FlashCTL_executeClearStatus(FLASHCTL);
  DL_FlashCTL_unprotectSector(FLASHCTL, addr, DL_FLASHCTL_REGION_SELECT_MAIN);
  result = (DL_FlashCTL_programMemoryFromRAM64WithECCGenerated(FLASHCTL, addr, w) == DL_FLASHCTL_COMMAND_STATUS_PASSED) ? BLT_TRUE : BLT_FALSE;
  BLT_INFO->prog_cyc += (t0 - (SysTick->VAL & 0x00FFFFFFu)) & 0x00FFFFFFu;
  BLT_INFO->prog_n++;
  return result;
}

/** \brief Erases the 1 kB sector that starts at addr. */
blt_bool FlashHwEraseSector(blt_addr addr)
{
  blt_int32u t0 = SysTick->VAL & 0x00FFFFFFu;
  blt_bool   result;

  if ((addr % DL_FLASHCTL_SECTOR_SIZE) != 0u)
  {
    return BLT_FALSE;
  }
  DL_FlashCTL_executeClearStatus(FLASHCTL);
  DL_FlashCTL_unprotectSector(FLASHCTL, addr, DL_FLASHCTL_REGION_SELECT_MAIN);
  result = (DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, addr, DL_FLASHCTL_COMMAND_SIZE_SECTOR) == DL_FLASHCTL_COMMAND_STATUS_PASSED) ? BLT_TRUE : BLT_FALSE;
  BLT_INFO->erase_cyc += (t0 - (SysTick->VAL & 0x00FFFFFFu)) & 0x00FFFFFFu;
  BLT_INFO->erase_n++;
  return result;
}

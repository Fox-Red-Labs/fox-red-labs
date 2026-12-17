/* SPDX-License-Identifier: BSD-3-Clause */
/* Example flash store for the kit's CRASHDUMP_ENABLE_FLASH switch on the LP-MSPM0L2228. BUILT ONLY: it was not run (see README, "Not run").
 * One 1 kB main-flash sector at CRASHDUMP_FLASH_ADDR is erased and written with the record. Main flash only; NONMAIN is never addressed.
 * Set CRASHDUMP_FLASH_ADDR (on the compiler line) to a sector above the end of your image; the default below is the last sector of the 256 kB flash. */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "crashdump.h"

#ifndef CRASHDUMP_FLASH_ADDR
#define CRASHDUMP_FLASH_ADDR 0x0003FC00u
#endif

#if CRASHDUMP_ENABLE_FLASH
int crashdump_flash_store_hook(const uint32_t *rec, uint32_t nwords)
{
    DL_FlashCTL_executeClearStatus(FLASHCTL);
    DL_FlashCTL_unprotectSector(FLASHCTL, CRASHDUMP_FLASH_ADDR, DL_FLASHCTL_REGION_SELECT_MAIN);
    if (DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, CRASHDUMP_FLASH_ADDR, DL_FLASHCTL_COMMAND_SIZE_SECTOR) != DL_FLASHCTL_COMMAND_STATUS_PASSED) return 1;
    for (uint32_t i = 0; i < nwords; i += 2) {
        uint32_t two[2] = {rec[i], i + 1 < nwords ? rec[i + 1] : 0xFFFFFFFFu};
        DL_FlashCTL_unprotectSector(FLASHCTL, CRASHDUMP_FLASH_ADDR, DL_FLASHCTL_REGION_SELECT_MAIN);
        if (DL_FlashCTL_programMemoryFromRAM64(FLASHCTL, CRASHDUMP_FLASH_ADDR + i * 4u, two) != DL_FLASHCTL_COMMAND_STATUS_PASSED) return 2;
    }
    return 0;
}
#endif

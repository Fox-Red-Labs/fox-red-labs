// Copyright 2026 Fox Red Labs
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Backing store for QMK's wear-leveling EEPROM on the MSPM0G518x: the top 2 kB of the 8 kB data flash bank (0x41D01800 to 0x41D01FFF), two 1 kB sectors.
// Writes are 64-bit words with generated ECC (the data flash needs whole 64-bit words). The code runs from main flash while the separate data flash bank is
// erased or programmed. An erased word reads all ones; the driver stores the bitwise complement so that QMK's "all zero is the reset state" holds.
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <hal.h>
#include <ti/driverlib/driverlib.h>
#include "wear_leveling_internal.h"

#define WL_BASE 0x41D01800u
#define WL_SECTOR_SIZE 1024u

bool backing_store_init(void) {
    return true;
}

bool backing_store_unlock(void) {
    DL_FlashCTL_executeClearStatus(FLASHCTL);
    DL_FlashCTL_unprotectDataMemory(FLASHCTL);
    return true;
}

bool backing_store_lock(void) {
    // the data flash stays unprotected until the next reset
    return true;
}

bool backing_store_erase(void) {
    for (uint32_t off = 0; off < WEAR_LEVELING_BACKING_SIZE; off += WL_SECTOR_SIZE) {
        uint32_t addr = WL_BASE + off;
        DL_FlashCTL_executeClearStatus(FLASHCTL);
        DL_FlashCTL_unprotectSector(FLASHCTL, addr, DL_FLASHCTL_REGION_SELECT_MAIN);
        DL_FlashCTL_eraseMemory(FLASHCTL, addr, DL_FLASHCTL_COMMAND_SIZE_SECTOR);
        if (!DL_FlashCTL_waitForCmdDone(FLASHCTL)) {
            return false;
        }
    }
    return true;
}

bool backing_store_write(uint32_t address, backing_store_int_t value) {
    uint64_t v = ~(uint64_t)value;
    uint32_t w[2] = {(uint32_t)v, (uint32_t)(v >> 32)};
    return DL_FlashCTL_programMemoryBlocking64WithECCGenerated(FLASHCTL, WL_BASE + address, w, 2, DL_FLASHCTL_REGION_SELECT_MAIN);
}

bool backing_store_read(uint32_t address, backing_store_int_t *value) {
    const volatile uint32_t *p = (const volatile uint32_t *)(WL_BASE + address);
    uint64_t v = (uint64_t)p[0] | ((uint64_t)p[1] << 32);
    *value = (backing_store_int_t)~v;
    return true;
}

// Copyright 2026 Fox Red Labs
// SPDX-License-Identifier: GPL-2.0-or-later
#include <hal.h>
#include <ti/driverlib/driverlib.h>
#include "ti_msp_dl_config.h"

// Runs from ChibiOS's start-up code after .data and .bss are set, before main(). SysConfig's code sets the PLL, the USB FLL, the pins and
// the powers; interrupts stay off until chSysInit() enables them.
void __late_init(void) {
    __disable_irq();
    SYSCFG_DL_init();
}

void __early_init(void) {}   // QMK renames this to __chibios_override___early_init and calls it from its own __early_init

void boardInit(void) {}

// Blocking console on UC0 (PA10, 115200) for bring-up messages.
void frl_dbg_puts(const char *s) {
    while (*s) {
        DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)*s++);
    }
}

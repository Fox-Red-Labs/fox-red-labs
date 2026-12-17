// Copyright 2026 Fox Red Labs
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#define MSPM0G518X_MCUCONF

// Must match the clock tree in board/qmk_g5187.syscfg (system PLL, 80 MHz).
#define MSPM0_CPUCLK_HZ 80000000U

// IRQ priorities: the Cortex-M0+ has 4 levels, 0 is the highest.
#define MSPM0_ST_IRQ_PRIORITY 1U
#define MSPM0_SERIAL_USE_UC0 FALSE
#define MSPM0_USB_USE_USB0 TRUE
#define MSPM0_USB_IRQ_PRIORITY 2

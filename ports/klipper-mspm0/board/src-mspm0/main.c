// Startup code on the TI MSPM0G3507
//
// Copyright (C) 2026  Fox Red Labs
//
// This file may be distributed under the terms of the GNU GPLv3 license.

#include "internal.h" // mspm0_power_up
#include "sched.h" // sched_main

// Power up and reset a peripheral through its power registers, then
// give it a few clocks to answer
void
mspm0_power_up(volatile uint32_t *pwren, volatile uint32_t *rstctl)
{
    *rstctl = MSPM0_RSTCTL_RESET;
    *pwren = MSPM0_PWREN_ENABLE;
    for (volatile int i = 0; i < 16; i++)
        ;
}

// Main entry point - called from armcm_boot.c:ResetHandler()
void
armcm_main(void)
{
    // The reset state already has SYSOSC at 32MHz driving MCLK, ULPCLK and
    // BUSCLK, which is the CLOCK_FREQ the timer and uart are set up for.
    sched_main();
}

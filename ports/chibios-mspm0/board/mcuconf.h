/*
    Driver configuration of the ChibiOS port to the TI MSPM0G518x. Written for
    this port. Licensed under the Apache License, Version 2.0.
*/

#ifndef MCUCONF_H
#define MCUCONF_H

#define MSPM0G518X_MCUCONF

/* Must match the clock tree in chibios_g5187.syscfg (PLL, HSCLK mux: 80 MHz). */
#define MSPM0_CPUCLK_HZ                     80000000U

/* IRQ priorities: the Cortex-M0+ has 4 levels, 0 is the highest. All of them may call kernel functions in the ARMv6-M port. */
#define MSPM0_ST_IRQ_PRIORITY               1U

/* SERIAL driver: UC0 (the probe's backchannel UART) is SD1. */
#define MSPM0_SERIAL_USE_UC0                TRUE
#define MSPM0_SERIAL_UC0_PRIORITY           2
/* USB: the block raises one NVIC line. */
#define MSPM0_USB_USE_USB0                  TRUE
#define MSPM0_USB_IRQ_PRIORITY             2

#endif /* MCUCONF_H */

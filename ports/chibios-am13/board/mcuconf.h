/*
    Driver configuration of the ChibiOS port to the TI AM13E230. Written for
    this port. Licensed under the Apache License, Version 2.0.
*/

#ifndef MCUCONF_H
#define MCUCONF_H

#define AM13E230_MCUCONF

/* Must match sysctl.SYSPLL_Qdiv in chibios.syscfg (32 gives 200 MHz). */
#define AM13_CPUCLK_HZ                      200000000U

/* IRQ priorities: 0 is the highest; kernel-callable ones must be 2 or more
   (CORTEX_MAX_KERNEL_PRIORITY), 15 is the lowest. */
#define AM13_ST_IRQ_PRIORITY                8U

/* SERIAL driver: UC4 is SD1. */
#define AM13_SERIAL_USE_UC4                 TRUE
#define AM13_SERIAL_UC4_PRIORITY            12

#endif /* MCUCONF_H */

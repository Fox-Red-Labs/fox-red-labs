/* Platform glue for nanoMODBUS on the LP-MSPM0G3507: UART0 with a receive ring and a 1 ms tick. */
#ifndef NMBS_PLATFORM_H
#define NMBS_PLATFORM_H

#include <stdint.h>
#include "nanomodbus.h"

void platform_init(void);                 /* starts the 1 ms tick and the UART receive interrupt */
void platform_conf(nmbs_platform_conf *c); /* fills a nanoMODBUS platform struct for RTU */
uint32_t platform_ms(void);               /* milliseconds since start */
uint32_t platform_rx_overruns(void);      /* bytes dropped because the ring was full */

#endif

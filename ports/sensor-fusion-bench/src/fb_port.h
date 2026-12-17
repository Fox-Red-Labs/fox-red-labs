/* Sensor-fusion benchmark: what a board supplies. SPDX-License-Identifier: BSD-3-Clause */
#ifndef FB_PORT_H
#define FB_PORT_H

#include <stdint.h>

void fb_port_init(void);         /* clock, console, cycle counter running */
uint32_t fb_port_cycles(void);   /* CPU clock cycles since start, modulo 2^32; one pass stays far below 2^32 */
uint32_t fb_port_clock_hz(void); /* the CPU clock the counter runs on */
void fb_port_putchar(char c);    /* console, blocking */

int fb_main(void); /* the benchmark; a board's main() calls fb_port_init() then this. Returns when done */

#endif

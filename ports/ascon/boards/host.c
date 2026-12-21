/* The same test on the computer that builds it: checks the program, its cycle numbers mean nothing. SPDX-License-Identifier: BSD-3-Clause */
#include <stdio.h>
#include <time.h>
#include "fb_port.h"
void fb_port_init(void) {}
uint32_t fb_port_cycles(void) { return (uint32_t) clock(); }
uint32_t fb_port_clock_hz(void) { return (uint32_t) CLOCKS_PER_SEC; }
void fb_port_putchar(char c) { if (c != '\r') putchar(c); }
int main(void) { return fb_main(); }

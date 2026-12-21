/* SPDX-License-Identifier: BSD-3-Clause
 *
 * Sensor-fusion benchmark, LP-AM243 (Cortex-R5F, R5FSS0-0, 800 MHz). RAM image loaded through the probe, no RTOS.
 * Start-up: the SDK's System_init(), Board_init(), Drivers_open() and Board_driversOpen() from the CoreMark example configuration (800 MHz, UART0 console),
 *   as ports/audio-dsp-r5f/ does.
 * Console: UART0 (the debug console the example configuration opens), polled: direct writes to the 16550 transmit
 *   register after waiting for the transmit-empty flag (same register use as ports/audio-dsp-r5f/src/board.c). 115200 8N1.
 * Time: the PMU cycle counter (PMCCNTR), divide-by-64 off, so it counts CPU cycles; 32 bit, wraps after 5.4 s at 800 MHz.
 *   The difference of two reads is right modulo 2^32 (as in ports/audio-dsp-r5f/src/board.c).
 */
#include <stdint.h>
#include "ti_drivers_config.h"
#include "ti_board_config.h"
#include "ti_drivers_open_close.h"
#include "ti_board_open_close.h"
#include "fb_port.h"

#define UART0 0x02800000u
#define U_THR (*(volatile uint32_t *) (UART0 + 0x00))
#define U_LSR (*(volatile uint32_t *) (UART0 + 0x14))

static void pmu_start(void)
{
    uint32_t v;
    __asm__ volatile("mrc p15, 0, %0, c9, c12, 0" : "=r"(v));
    v |= 5u;  /* E = 1 (enable), C = 1 (reset the cycle counter) */
    v &= ~8u; /* D = 0: count every cycle, not every 64th */
    __asm__ volatile("mcr p15, 0, %0, c9, c12, 0" ::"r"(v));
    v = 0x80000000u;
    __asm__ volatile("mcr p15, 0, %0, c9, c12, 1" ::"r"(v)); /* PMCNTENSET: cycle counter on */
}

void fb_port_init(void)
{
    System_init();
    Board_init();
    Drivers_open(); /* opens UART0: without it the first character waits for ever on the transmit-empty flag */
    Board_driversOpen();
    pmu_start();
}

uint32_t fb_port_cycles(void)
{
    uint32_t v;
    __asm__ volatile("mrc p15, 0, %0, c9, c13, 0" : "=r"(v));
    return v;
}

uint32_t fb_port_clock_hz(void) { return 800000000u; }

void fb_port_putchar(char c)
{
    while (!(U_LSR & 0x20u)) {
    }
    U_THR = (uint32_t) (unsigned char) c;
}

int main(void)
{
    fb_port_init();
    (void) fb_main();
    for (;;) {
    }
}

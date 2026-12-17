/* SPDX-License-Identifier: BSD-3-Clause
 *
 * Sensor-fusion benchmark, board file for the LP-MSPM33C321A (MSPM33C321A, Cortex-M33 with FPU, 160 MHz from SYSPLL).
 * Console: UC12 on PA10 (TX) and PA11 (RX), the XDS110 back-channel, 115200 8N1, polled.
 * Cycles: the DWT cycle counter, which counts every CPU clock with no interrupt (the method of
 * am13e230/bench/m33_timer.h). It is 32 bits and wraps after 26.8 s at 160 MHz; a pass here is far shorter.
 */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "fb_port.h"

void fb_port_init(void)
{
    SYSCFG_DL_init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t fb_port_cycles(void) { return DWT->CYCCNT; }

uint32_t fb_port_clock_hz(void) { return CPUCLK_FREQ; }

void fb_port_putchar(char c)
{
    while (DL_UART_isTXFIFOFull(UART_0_INST)) {}
    DL_UART_transmitData(UART_0_INST, (uint8_t)c);
}

int main(void)
{
    fb_port_init();
    fb_main();
    for (;;) {
        __WFI();
    }
}

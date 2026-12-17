/* SPDX-License-Identifier: BSD-3-Clause
 *
 * Sensor-fusion benchmark, board file for the LP-MSPM0G3507 (MSPM0G3507, Cortex-M0+, no FPU, 80 MHz from SYSPLL).
 * Console: UART0 on PA10 (TX) and PA11 (RX), the XDS110 back-channel, 115200 8N1, polled.
 * Cycles: the Cortex-M0+ has no cycle counter, so SysTick counts the CPU clock down from 0xFFFFFF and an interrupt
 * counts the wraps (the method of mspm0g3507/mcu-bench/sdk-common/bench_timer.h). The wrap interrupt costs a few tens
 * of cycles every 16.8 million; it is inside the timed passes and inside the empty pass alike.
 */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "fb_port.h"

static volatile uint32_t g_wraps;

void SysTick_Handler(void) { g_wraps++; }

void fb_port_init(void)
{
    SYSCFG_DL_init();
    SysTick->CTRL = 0;
    SysTick->LOAD = 0xFFFFFFu;
    SysTick->VAL = 0;
    g_wraps = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
    __enable_irq();
}

uint32_t fb_port_cycles(void)
{
    uint32_t hi, lo;
    do { /* read again when a wrap fell between the two reads */
        hi = g_wraps;
        lo = SysTick->VAL;
    } while (hi != g_wraps);
    return (hi << 24) + (0xFFFFFFu - lo);
}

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

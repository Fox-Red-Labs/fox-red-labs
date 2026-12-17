/* SPDX-License-Identifier: BSD-3-Clause
 *
 * The benchmark layer's board file for the LP-MSPM33C321A (MSPM33C321A, Cortex-M33, 160 MHz).
 * Clock: TI's sysctl_mclk_syspll set-up (SYSPLL, 2 flash wait states, caches on), written by SysConfig from mlperf.syscfg.
 * Console: UC12 on PA10 (TX) and PA11 (RX), the XDS110 back-channel, 115200 8N1, polled (no interrupt).
 * Time: SysTick at 1 kHz from the CPU clock; see mlp_timebase.h.
 */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "mlp_port.h"
#include "mlp_timebase.h"

static volatile uint32_t g_ms;

void SysTick_Handler(void) { g_ms++; }

void mlp_port_init(void)
{
    SYSCFG_DL_init();
    SysTick->CTRL = 0;
    SysTick->LOAD = CPUCLK_FREQ / 1000u - 1u;
    SysTick->VAL = 0;
    g_ms = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
}

int mlp_port_getchar(void)
{
    while (DL_UART_isRXFIFOEmpty(UART_0_INST)) {}
    return (int)DL_UART_receiveData(UART_0_INST);
}

void mlp_port_putchar(char c)
{
    while (DL_UART_isTXFIFOFull(UART_0_INST)) {}
    DL_UART_transmitData(UART_0_INST, (uint8_t)c);
}

unsigned long mlp_port_micros(void)
{
    uint32_t ms1, ms2, val, p1, p2;
    do {   /* retry when a reload or its interrupt fell inside the reading */
        ms1 = g_ms;
        p1 = SCB->ICSR & SCB_ICSR_PENDSTSET_Msk;
        val = SysTick->VAL;
        p2 = SCB->ICSR & SCB_ICSR_PENDSTSET_Msk;
        ms2 = g_ms;
    } while (ms1 != ms2 || p1 != p2);
    return mlp_micros_calc(ms2, val, p2 != 0, SysTick->LOAD + 1u, CPUCLK_FREQ / 1000000u);
}

int main(void)
{
    mlp_main();
    return 0;
}

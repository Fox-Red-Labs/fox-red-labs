/* SPDX-License-Identifier: BSD-3-Clause
 *
 * LP-MSPM0G5187 (Cortex-M0+ at 80 MHz) for the benchmark layer, plain core, no NPU: the console is the XDS110
 * backchannel UART (UC0, PA10 TX, PA11 RX, 115200 baud, polled, from mlperf-cpu.syscfg). Microseconds come from SysTick
 * with a wrap count (the shared lab timer, mspm0g3507/mcu-bench/sdk-common/bench_timer.h): 64-bit cycles divided by 80.
 * The NPU image of the same benchmark is mspm0g5187/mlperf-tiny/firmware/ (TI's compiled model, not TFLM).
 */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "../../../../mspm0g3507/mcu-bench/sdk-common/bench_timer.h"
#include "mlp_port.h"

void mlp_port_init(void)
{
    SYSCFG_DL_init();
    bench_timer_start();
}

int mlp_port_getchar(void)
{
    while (DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) { }
    return (int)(UART_0_INST->uart->RXDATA & 0xFF);
}

void mlp_port_putchar(char c)
{
    while (DL_UART_Main_isTXFIFOFull(UART_0_INST)) { }
    DL_UART_Main_transmitData(UART_0_INST, (uint8_t)c);
}

unsigned long mlp_port_micros(void)
{
    return (unsigned long)(bench_cycles() / (CPUCLK_FREQ / 1000000u));
}

int main(void)
{
    mlp_main();
    return 0;
}

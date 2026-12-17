/*
 * Name shim: ports/canopennode/board/main.c includes "ti_msp_dl_config.h", the file SysConfig writes for an MSPM0 chip.
 * On the AM13E230 SysConfig writes ti_sdk_dl_config.h, and a few names differ. This header maps the names main.c uses, so main.c itself
 * changes only in the lines build.sh rewrites (banner, SysTick reload, microsecond count, start-up call, receive interrupt).
 */
#ifndef AM13_TI_MSP_DL_CONFIG_H
#define AM13_TI_MSP_DL_CONFIG_H
#include "device.h"
#include "ti_sdk_dl_config.h"

#define CPUCLK_FREQ                     CPUCLK_FREQ_HZ
#define UART_0_INST_IRQHandler          UART_0_INT_Handler
#define GPIO_LEDS_PORT                  GPIO_LED_PORT
#define GPIO_LEDS_USER_LED_1_PIN        GPIO_LED_LED4_PIN
#define DL_SYSCTL_RESET_SYSRST          DL_SYSCTL_RESET_SYS

/* SysConfig leaves the UART receive interrupt off and the receive FIFO threshold at one half; the console wants one interrupt a byte. */
static inline void am13_console_rx_irq_enable(void)
{
    DL_UART_setRXFIFOThreshold(UART_0_INST, DL_UART_RX_FIFO_LEVEL_NOT_EMPTY);
    DL_UART_enableInterrupt(UART_0_INST, DL_UART_INTERRUPT_RX);
    NVIC_EnableIRQ(UART_0_INT);
}
#endif

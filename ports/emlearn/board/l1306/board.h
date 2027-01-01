/* What emlearn's board/main.c needs from a board: this is the LP-MSPM0L1306 (UART0 on PA8/PA9 at 921,600 baud, SysTick as the cycle counter).
 * Another board gives its own board.h in its own folder and puts that folder on the include path instead. */
#ifndef BOARD_H
#define BOARD_H
#include <stdint.h>
#include "ti_msp_dl_config.h"

extern uint32_t __STACK_END;                 /* linker: top of the stack */
#define BOARD_STACK_TOP ((uint8_t *)&__STACK_END)
#define BOARD_CPU_HZ    CPUCLK_FREQ

static inline void board_cyc_start(void) { SysTick->LOAD = 0xFFFFFF; SysTick->VAL = 0; SysTick->CTRL = 5; }
static inline uint32_t board_cyc_now(void) { return (0xFFFFFFu - SysTick->VAL) & 0xFFFFFFu; }
static inline uint32_t board_cyc_since(uint32_t t0) { return (board_cyc_now() - t0) & 0xFFFFFFu; }   /* the 24-bit counter wraps every 0.52 s */
static inline uint8_t *board_sp(void) { return (uint8_t *)__get_MSP(); }
static inline void board_init(void)
{
    SYSCFG_DL_init();
    board_cyc_start();
    DL_GPIO_setPins(GPIO_LED_PORT, GPIO_LED_PIN_PIN);      /* LED1 off (active low) */
}
static inline uint8_t board_getc(void)       /* waits */
{
    while (DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) {}
    return DL_UART_Main_receiveData(UART_0_INST);
}
static inline void board_putc(uint8_t b) { DL_UART_Main_transmitDataBlocking(UART_0_INST, b); }
#endif

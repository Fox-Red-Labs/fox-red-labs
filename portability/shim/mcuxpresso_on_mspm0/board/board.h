/* Board layer for the LP-MSPM0G3507, written to the names NXP's board.h gives an example (BOARD_InitHardware and the debug UART). */
#ifndef BOARD_H_
#define BOARD_H_
#include "fr_mcux_mspm0.h"
#define BOARD_DEBUG_UART_BAUDRATE 115200U
#define BOARD_DEBUG_UART_INSTANCE 0U
#define BOARD_DEBUG_UART_CLK_FREQ FR_CPUCLK_HZ
static inline void BOARD_InitDebugConsole(void) { DbgConsole_Init(BOARD_DEBUG_UART_INSTANCE, BOARD_DEBUG_UART_BAUDRATE, kSerialPort_Uart, BOARD_DEBUG_UART_CLK_FREQ); }
static inline void BOARD_InitHardware(void) {
  fr_core_init();                       /* SysConfig clock tree, GPIO power, 1 ms SysTick */
  fr_gpio_in(GPIOB, 21, 1);             /* S2 with its pull-up: NXP keeps pin settings in pin_mux.c */
  BOARD_InitDebugConsole();
}
#endif

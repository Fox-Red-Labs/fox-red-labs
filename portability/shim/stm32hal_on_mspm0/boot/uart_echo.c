/* Echoes every byte received on the backchannel UART (PA10 TX, PA11 RX) at 9600 baud, 8N1: proves the Mac-to-chip direction of the probe's serial path,
   which the ROM bootloader proof depends on. BOARD=mspm0g3519 build.sh uart_echo boards/mspm0g3519/selftest.syscfg boot/uart_echo.c -DUSE_HAL_DRIVER */
#include <string.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart1 = { .Instance = USART1, .Init = { 9600, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
int main(void) {
  uint8_t b;
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart1);
  HAL_UART_Transmit(&huart1, (const uint8_t *)"ECHO ready\r\n", 12, 1000);
  for (;;) if (HAL_UART_Receive(&huart1, &b, 1, 100) == HAL_OK) HAL_UART_Transmit(&huart1, &b, 1, 100);
}

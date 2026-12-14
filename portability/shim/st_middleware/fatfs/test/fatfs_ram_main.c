/* Board main for the FatFs RAM-disk test: the console is the HAL's USART1, as in the layer's selftest. Builds only until a board run is recorded. */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "stm32_hal_mspm0.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
void fr_out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
int fatfs_ram_test(void);
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  fr_out("\r\nBOOT fatfs_ram_test\r\n");
  int rc = fatfs_ram_test();
  (void)rc; for (;;) { }
}

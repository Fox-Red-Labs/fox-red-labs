/* Logger driver on ST's HAL: USART1 (the LaunchPad kit's console), 115200 8N1, blocking transmit. */
#include "drv.h"
static UART_HandleTypeDef huart1;
static uint32_t total;
void log_init(void) {
  huart1.Instance = USART1;
  huart1.Init.BaudRate = 115200;
  huart1.Init.WordLength = UART_WORDLENGTH_8B;
  huart1.Init.StopBits = UART_STOPBITS_1;
  huart1.Init.Parity = UART_PARITY_NONE;
  huart1.Init.Mode = UART_MODE_TX_RX;
  huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart1.Init.OverSampling = UART_OVERSAMPLING_16;
  HAL_UART_Init(&huart1);
}
int log_write(const char *s, uint16_t n) {
  if (HAL_UART_Transmit(&huart1, (const uint8_t *)s, n, 1000) != HAL_OK) return 1;
  total += n; return 0;
}
uint32_t log_total(void) { return total; }

/* First proof: tick, GPIO and UART on the ST names only. */
#include <stdio.h>
static UART_HandleTypeDef huart = { .Instance = USART2, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
int main(void) {
  HAL_Init();
  HAL_UART_Init(&huart);
  GPIO_InitTypeDef g = { GPIO_PIN_5, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW, 0 };
  HAL_GPIO_Init(GPIOA, &g);
  for (int i = 0; ; i++) {
    HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
    char b[64]; int n = snprintf(b, sizeof b, "smoke %d tick=%lu\r\n", i, (unsigned long)HAL_GetTick());
    HAL_UART_Transmit(&huart, (uint8_t *)b, (uint16_t)n, 1000);
    HAL_Delay(500);
  }
}

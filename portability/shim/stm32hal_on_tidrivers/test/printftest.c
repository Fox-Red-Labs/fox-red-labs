/* Which printf forms reach the console: literal text, %u, %s, %d, putchar. */
#include <stdio.h>
static UART_HandleTypeDef huart = { .Instance = USART2, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
int main(void) {
  HAL_Init(); HAL_UART_Init(&huart);
  for (int i = 0; ; i++) {
    printf("PRINTF literal %d\r\n", i);
    printf("PRINTF u=%u s=%s\r\n", (unsigned)HAL_GetTick(), "str");
    putchar('P'); putchar('C'); putchar('\r'); putchar('\n');
    HAL_Delay(500);
  }
}

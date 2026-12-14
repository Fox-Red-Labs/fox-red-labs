/* Why ST's TIM_TimeBase prints nothing: a 1 s time base whose callback toggles the LED (BSP trace on) and counts; main prints the count. */
#include <stdio.h>
static UART_HandleTypeDef huart = { .Instance = USART2, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static TIM_HandleTypeDef htim2 = { .Instance = TIM2, .Init = { 9599, 0, 9999, 0, 0, 0 } };
static volatile int n_cb, mode;
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; n_cb++; if (mode) BSP_LED_Toggle(LED4); }
int main(void) {
  HAL_Init(); HAL_UART_Init(&huart); BSP_LED_Init(LED4);
  printf("TIMCB start SystemCoreClock=%lu\r\n", (unsigned long)SystemCoreClock);
  HAL_TIM_Base_Init(&htim2); HAL_StatusTypeDef r = HAL_TIM_Base_Start_IT(&htim2);
  printf("TIMCB start returned %d\r\n", (int)r);
  for (int i = 0; ; i++) { HAL_Delay(1000); if (i == 3) mode = 1; printf("TIMCB i=%d callbacks=%d mode=%d\r\n", i, n_cb, mode); }
}

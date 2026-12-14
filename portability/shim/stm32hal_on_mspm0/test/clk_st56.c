/* Probe: ST's examples set the clock first (HSI, PLL M4 N70 R5 = 56 MHz) and open the console after. Prints once a second; the layer's clock state is read through the debugger. */
#include <stdio.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
int main(void) {
  SYSCFG_DL_init(); HAL_Init();
#ifndef CLK_ST56_NO_SWITCH
  RCC_OscInitTypeDef o = {0}; RCC_ClkInitTypeDef c = {0};
  o.OscillatorType = RCC_OSCILLATORTYPE_HSI; o.HSIState = RCC_HSI_ON; o.HSIDiv = RCC_HSI_DIV1; o.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  o.PLL.PLLState = RCC_PLL_ON; o.PLL.PLLSource = RCC_PLLSOURCE_HSI; o.PLL.PLLM = RCC_PLLM_DIV4; o.PLL.PLLN = 70; o.PLL.PLLP = RCC_PLLP_DIV10; o.PLL.PLLQ = RCC_PLLQ_DIV5; o.PLL.PLLR = RCC_PLLR_DIV5;
  int r1 = (int)HAL_RCC_OscConfig(&o);
  c.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1; c.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK; c.AHBCLKDivider = RCC_SYSCLK_DIV1; c.APB1CLKDivider = RCC_HCLK_DIV1;
  int r2 = (int)HAL_RCC_ClockConfig(&c, FLASH_LATENCY_2);
#else
  int r1 = 0, r2 = 0;
#endif
  HAL_UART_Init(&huart);
  for (unsigned i = 0;; i++) {
    char b[100]; int n = snprintf(b, sizeof b, "CLK56 %u osc %d clk %d HCLK %u\r\n", i, r1, r2, (unsigned)HAL_RCC_GetHCLKFreq());
    HAL_UART_Transmit(&huart, (const uint8_t *)b, (uint16_t)n, 1000); HAL_Delay(1000);
  }
}

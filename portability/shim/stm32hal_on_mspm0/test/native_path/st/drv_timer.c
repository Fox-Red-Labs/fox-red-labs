/* Timer driver on ST's HAL: TIM2, update interrupt every millisecond (bus clock / 160 / 200). */
#include "drv.h"
static TIM_HandleTypeDef htim2;
static volatile uint32_t ticks;
void timer_init(void) {
  htim2.Instance = TIM2;
  htim2.Init.Prescaler = 160 - 1;
  htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
  htim2.Init.Period = 200 - 1;
  htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
  HAL_TIM_Base_Init(&htim2);
  HAL_NVIC_SetPriority(TIM2_IRQn, 1, 0);
  HAL_NVIC_EnableIRQ(TIM2_IRQn);
}
void timer_start(void) { HAL_TIM_Base_Start_IT(&htim2); }
void timer_stop(void) { HAL_TIM_Base_Stop_IT(&htim2); }
uint32_t timer_ticks(void) { return ticks; }
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { if (h->Instance == TIM2) ticks++; }

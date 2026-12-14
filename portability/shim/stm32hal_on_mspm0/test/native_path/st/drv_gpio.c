/* GPIO driver on ST's HAL. */
#include "drv.h"
#define LED_PORT GPIOA
#define LED_PIN  GPIO_PIN_0
void gpio_init(void) {
  __HAL_RCC_GPIOA_CLK_ENABLE();
  GPIO_InitTypeDef g = {0};
  g.Pin = LED_PIN; g.Mode = GPIO_MODE_OUTPUT_PP; g.Pull = GPIO_NOPULL; g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LED_PORT, &g);
  HAL_GPIO_WritePin(LED_PORT, LED_PIN, GPIO_PIN_RESET);
}
void gpio_write(int level) { HAL_GPIO_WritePin(LED_PORT, LED_PIN, level ? GPIO_PIN_SET : GPIO_PIN_RESET); }
void gpio_toggle(void) { HAL_GPIO_TogglePin(LED_PORT, LED_PIN); }
int gpio_read(void) { return HAL_GPIO_ReadPin(LED_PORT, LED_PIN) == GPIO_PIN_SET; }

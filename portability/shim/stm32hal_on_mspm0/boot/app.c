/* The application behind boot/st_bootloader.c: linked at 0x8000 (FR_APP_OFFSET=0x8000), it prints where its vector table is and counts SysTick interrupts.
   Every line after the bootloader's jump proves the jump: VTOR reads the application's address, and HAL_GetTick advances because the SysTick vector
   was fetched from the application's own table. */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"

static UART_HandleTypeDef huart1 = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void say(const char *s) { HAL_UART_Transmit(&huart1, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static volatile uint32_t systick_irqs;
void SysTick_Handler(void) { HAL_IncTick(); systick_irqs++; }   /* as in ST's stm32xxxx_it.c: reached through the application's own vector table */

int main(void) {
  char line[120];
  SYSCFG_DL_init();
  HAL_Init();
  HAL_UART_Init(&huart1);
  snprintf(line, sizeof line, "APP start vtor=0x%08x main at 0x%08x\r\n", (unsigned)SCB->VTOR, (unsigned)(uintptr_t)&main); say(line);
  for (int i = 1; i <= 5; i++) {
    HAL_Delay(1000);
    snprintf(line, sizeof line, "APP tick=%u systick_irqs=%u t=%d s\r\n", (unsigned)HAL_GetTick(), (unsigned)systick_irqs, i); say(line);
  }
  say("APP DONE\r\n");
  for (;;) { }
}

/* A custom bootloader written the way ST's application notes show it (AN4767 style): it sits at flash address 0, checks the application at an offset,
   points the vector table at it with SCB->VTOR, loads the application's stack pointer with __set_MSP and calls its reset handler through a function pointer.
   Everything but the final jump is ST's HAL (UART console, tick). Build: FR_APP_OFFSET is for the application, not for this file.
   BOARD=mspm0g3519 build.sh boot_loader boards/mspm0g3519/selftest.syscfg boot/st_bootloader.c -DUSE_HAL_DRIVER */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"

#define APPLICATION_ADDRESS 0x00008000u        /* ST code names it like this; the application is linked here (FR_APP_OFFSET=0x8000) */

static UART_HandleTypeDef huart1 = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void say(const char *s) { HAL_UART_Transmit(&huart1, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }

typedef void (*pFunction)(void);

int main(void) {
  char line[96];
  SYSCFG_DL_init();
  HAL_Init();
  HAL_UART_Init(&huart1);
  snprintf(line, sizeof line, "\r\nBL boot reset_cause=0x%x vtor=0x%08x\r\n", (unsigned)DL_SYSCTL_getResetCause(), (unsigned)SCB->VTOR); say(line);
  uint32_t sp = *(volatile uint32_t *)APPLICATION_ADDRESS, pc = *(volatile uint32_t *)(APPLICATION_ADDRESS + 4u);
  snprintf(line, sizeof line, "BL app at 0x%08x: sp=0x%08x reset=0x%08x\r\n", (unsigned)APPLICATION_ADDRESS, (unsigned)sp, (unsigned)pc); say(line);
  if (!fr_app_valid(APPLICATION_ADDRESS)) { say("BL no valid application, staying in the bootloader\r\n"); for (;;) { HAL_Delay(1000); say("BL waiting\r\n"); } }
  say("BL application valid, jumping\r\n");
  HAL_Delay(20);                                          /* let the console line leave the UART before the application re-initialises it */
  fr_jump_to_app(APPLICATION_ADDRESS);                    /* __disable_irq, SysTick off, NVIC cleared, SCB->VTOR, __set_MSP, call through a pFunction */
  say("BL jump returned\r\n");
  for (;;) { }
}

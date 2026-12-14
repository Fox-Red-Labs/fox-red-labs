/* An ST-style program that asks for the system bootloader, as ST code does with its "jump to system memory" routine (AN2606): here it calls fr_jump_to_bsl(),
   which resets the chip into TI's ROM bootloader. boot/bsl_host.py on the Mac talks to the bootloader over the backchannel UART.
   BOARD=mspm0g3519 build.sh boot_app_bsl boards/mspm0g3519/selftest.syscfg boot/app_bsl.c -DUSE_HAL_DRIVER */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"

static UART_HandleTypeDef huart1 = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void say(const char *s) { HAL_UART_Transmit(&huart1, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }

int main(void) {
  char line[100];
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart1);
  snprintf(line, sizeof line, "\r\nAPP boot reset_cause=0x%x\r\n", (unsigned)DL_SYSCTL_getResetCause()); say(line);
  HAL_Delay(2000);
  say("APP calling fr_jump_to_bsl\r\n");
  HAL_Delay(50);                                           /* let the line leave the UART */
#ifdef FR_HAS_BSL_JUMP
  fr_jump_to_bsl();
#else
  say("APP no BSL jump on this chip\r\n");
#endif
  for (;;) { }
}

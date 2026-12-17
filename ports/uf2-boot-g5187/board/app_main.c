/* SPDX-License-Identifier: BSD-3-Clause */
// Test application for the UF2 bootloader, linked at 0x4000. It prints a banner line on the backchannel UART (PA10, 115200 baud)
// at start and one tick line a second, blinks the green LED, and, when built with REQUEST_AFTER_S > 0, asks for the bootloader
// after that many seconds by writing the magic word to the last 16 bytes of RAM and resetting. APP_NAME is the banner.
#include "ti_msp_dl_config.h"
#include "layout.h"

#ifndef APP_NAME
#define APP_NAME "alpha"
#endif
#ifndef REQUEST_AFTER_S
#define REQUEST_AFTER_S 0
#endif
static volatile uint32_t gTicks;
void SysTick_Handler(void) { gTicks++; }

static void put(const char *s) { while (*s) DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t) *s++); }
static void putu(uint32_t v) { char b[11]; int i = 10; b[i] = 0; do { b[--i] = (char) ('0' + v % 10); v /= 10; } while (v); put(&b[i]); }

int main(void) {
  SYSCFG_DL_init();
  put("UF2-APP " APP_NAME " start vtor="); putu(SCB->VTOR); put("\r\n");
  uint32_t t_led = 0, t_msg = 0, n = 0; bool on = false;
  while (1) {
    if (gTicks - t_led >= 500) { t_led = gTicks; on = !on; if (on) DL_GPIO_setPins(GPIO_LED_PORT, GPIO_LED_GREEN_PIN); else DL_GPIO_clearPins(GPIO_LED_PORT, GPIO_LED_GREEN_PIN); }
    if (gTicks - t_msg >= 1000) {
      t_msg = gTicks; n++;
      put("UF2-APP " APP_NAME " tick "); putu(n); put("\r\n");
#if REQUEST_AFTER_S > 0
      if (n >= REQUEST_AFTER_S) {
        put("UF2-APP " APP_NAME " requesting bootloader\r\n");
        while (!DL_UART_Main_isTXFIFOEmpty(UART_0_INST) || DL_UART_Main_isBusy(UART_0_INST)) {}
        FRL_BOOT_FLAG = FRL_BOOT_MAGIC;
        NVIC_SystemReset();
      }
#endif
    }
  }
}

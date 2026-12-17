// Application for the DFU bootloader: prints its version line on the backchannel UART (PA10 TX, 115200 baud) once a
// second and exposes the DFU runtime interface, so "dfu-util -e" can ask it to detach into the bootloader.
#include <string.h>
#include "ti_msp_dl_config.h"
#include "bsp/board_api.h"
#include "tusb.h"
#include "layout.h"

#ifndef APP_VERSION
#define APP_VERSION 1
#endif

static uint32_t detach_at_ms;

void tud_dfu_runtime_reboot_to_dfu_cb(void) {   // called while the DETACH request is being answered: reset a moment later
  detach_at_ms = board_millis() + 60; if (!detach_at_ms) detach_at_ms = 1;
}

static void put(const char *s) { while (*s) DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t) *s++); }
static void putu(uint32_t v) { char b[11]; int i = 10; b[i] = 0; do { b[--i] = (char) ('0' + v % 10); v /= 10; } while (v); put(&b[i]); }

int main(void) {
  board_init();
  tusb_rhport_init_t dev_init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO};
#ifndef FRL_NO_USB_INIT          // experiment only: an image that runs but never starts the USB stack
  tusb_init(BOARD_TUD_RHPORT, &dev_init);
#endif
  board_init_after_tusb();
  put("FRL-DFU app v"); putu(APP_VERSION); put(" start, vtor="); putu(SCB->VTOR); put("\r\n");
  uint32_t t_led = 0, t_msg = 0, n = 0; bool on = false;
  while (1) {
    tud_task();
    if (board_millis() - t_led >= 500) { t_led = board_millis(); on = !on; board_led_write(on); }   // slow blink = application
    if (board_millis() - t_msg >= 1000) {
      t_msg = board_millis(); n++;
      put("FRL-DFU app v"); putu(APP_VERSION); put(" tick "); putu(n); put(tud_mounted() ? " usb=configured\r\n" : " usb=not-configured\r\n");
    }
    if (detach_at_ms && (int32_t) (board_millis() - detach_at_ms) >= 0) {
      put("FRL-DFU app v"); putu(APP_VERSION); put(" detach\r\n");
      while (!DL_UART_Main_isTXFIFOEmpty(UART_0_INST) || DL_UART_Main_isBusy(UART_0_INST)) {}
      FRL_BOOT_FLAG = FRL_BOOT_MAGIC;
      NVIC_SystemReset();
    }
  }
}

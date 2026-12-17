// CDC echo with flow control, for the host check. Upstream's cdc_msc main writes what it read without checking
// that the transmit FIFO had room, so a sender that outruns the host's reads loses bytes (see README).
// This loop reads only as many bytes as the transmit FIFO can take, so nothing is dropped.
#include <stdint.h>
#include <stdbool.h>
#include "bsp/board_api.h"
#include "tusb.h"

static uint32_t blink_ms = 250;  // 250 ms not mounted, 1000 ms mounted, 2500 ms suspended

void tud_mount_cb(void)   { blink_ms = 1000; }
void tud_umount_cb(void)  { blink_ms = 250; }
void tud_suspend_cb(bool remote_wakeup_en) { (void) remote_wakeup_en; blink_ms = 2500; }
void tud_resume_cb(void)  { blink_ms = tud_mounted() ? 1000 : 250; }

static void echo_task(void) {
  uint32_t avail = tud_cdc_available();
  if (avail) {
    uint32_t room = tud_cdc_write_available();
    uint32_t n = avail < room ? avail : room;
    if (n > 64) n = 64;
    if (n) {
      uint8_t buf[64];
      n = tud_cdc_read(buf, n);
      tud_cdc_write(buf, n);
    }
  }
  tud_cdc_write_flush();
}

static void led_task(void) {
  static uint32_t t0;
  static bool on;
  if (board_millis() - t0 < blink_ms) return;
  t0 += blink_ms;
  on = !on;
  board_led_write(on);
}

int main(void) {
  board_init();
  tusb_rhport_init_t dev_init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO};
  tusb_init(BOARD_TUD_RHPORT, &dev_init);
  board_init_after_tusb();
  while (1) {
    tud_task();
    echo_task();
    led_task();
  }
}

// Board layer for TinyUSB on the LP-MSPM0G5187 (USBFS0, device mode, no RTOS).
// Provides what TinyUSB's examples expect from hw/bsp/<family>/family.c: board_init, the millisecond
// clock, the LED, a unique id for the USB serial string, and the USB interrupt handler.
// Clock tree, GPIO and SysTick come from SysConfig (tusb_cdc.syscfg). The USB power, mode and
// interrupt steps follow the order in TI's tinyusb board layer for this chip family.

#include <stdint.h>
#include <stdbool.h>
#include "ti_msp_dl_config.h"
#include "bsp/board_api.h"
#include "tusb.h"

// USB peripheral wrapper constants (hw_usb.h keeps these under other names)
#define FRL_USB_RSTCTL_KEY_UNLOCK_W (0xB1000000U)
#define FRL_USB_RSTCTL_STKYCLR      (0x00000002U)
#define FRL_USB_RSTCTL_ASSERT       (0x00000001U)
#define FRL_USB_PWREN_KEY_UNLOCK_W  (0x26000000U)
#define FRL_USB_PWREN_ENABLE        (0x00000001U)
#define FRL_USB_USBMODE_DEVICEONLY  (0x00000002U)
#define FRL_USB_USBMODE_PHY_USB     (0x00000010U)
#define FRL_USB_ICLR_INTRUSB        (0x00000004U)
#define FRL_USB_ICLR_VUSBPWRDN      (0x00000008U)

static volatile uint32_t gTicks;
static uint32_t frl_cycles_now(void);
volatile uint32_t gFrlCycles[2] = {0xFFFFFFFFu, 0xFFFFFFFFu};

void SysTick_Handler(void) { gTicks++; }

uint32_t tusb_time_millis_api(void) { return gTicks; }
uint32_t board_millis(void) { return gTicks; }

// The wrapper raises one NVIC line (USBFS0_INT); the MUSB core's own flags are read in tud_int_handler.
void USBFS0_IRQHandler(void) { tud_int_handler(0); }

void board_init(void) {
  USBFS0->GPRCM.RSTCTL = FRL_USB_RSTCTL_KEY_UNLOCK_W | FRL_USB_RSTCTL_STKYCLR | FRL_USB_RSTCTL_ASSERT;

  SYSCFG_DL_init();  // PLL to 80 MHz, USB FLL on SOF, SysTick 1 ms, LED pin

  USBFS0->GPRCM.PWREN = FRL_USB_PWREN_KEY_UNLOCK_W | FRL_USB_PWREN_ENABLE;
  while ((USBFS0->GPRCM.PWREN & FRL_USB_PWREN_ENABLE) == 0) {}
  while ((SYSCTL->SOCLOCK.SYSSTATUS & SYSCTL_SYSSTATUS_USBFS0READY_MASK) != SYSCTL_SYSSTATUS_USBFS0READY_TRUE) {}

  // Device only, on-chip USB PHY (this also routes PA26 DM and PA27 DP)
  USBFS0->USBMODE |= FRL_USB_USBMODE_DEVICEONLY | FRL_USB_USBMODE_PHY_USB;

  // The NVIC line stays enabled; TinyUSB's enable and disable act on the wrapper's IMASK (musb_ti.h patch)
  NVIC_ClearPendingIRQ(USBFS0_INT_IRQn);
  USBFS0->CPU_INT.ICLR = FRL_USB_ICLR_INTRUSB | FRL_USB_ICLR_VUSBPWRDN;
  (void) USBFS0->REGISTERS.USBIS;
  NVIC_EnableIRQ(USBFS0_INT_IRQn);
  gFrlCycles[0] = frl_cycles_now();
}

void board_led_write(bool state) {
  if (state) DL_GPIO_setPins(GPIO_LED_PORT, GPIO_LED_GREEN_PIN);
  else       DL_GPIO_clearPins(GPIO_LED_PORT, GPIO_LED_GREEN_PIN);
}

uint32_t board_button_read(void) { return 0; }

// Milliseconds from the start of SysTick (inside board_init) to the end of tusb_init, where the pull-up is
// switched on. A debugger reads it, because with no host cable nothing else shows that the stack came up.
// gFrlCycles[0]: CPU cycles (80 MHz) from SysTick start to the end of board_init; [1]: to the end of tusb_init.
static uint32_t frl_cycles_now(void) {
  uint32_t t1, v, t2;
  do { t1 = gTicks; v = SysTick->VAL; t2 = gTicks; } while (t1 != t2);
  return t1 * (SysTick->LOAD + 1u) + (SysTick->LOAD - v);
}
void board_init_after_tusb(void) { gFrlCycles[1] = frl_cycles_now(); }
void board_reset_to_bootloader(void) {}

// Serial string source: the chip's 32-bit trace id, so each chip has its own
size_t board_get_unique_id(uint8_t id[], size_t max_len) {
  uint32_t t = DL_FactoryRegion_getTraceID();
  size_t n = max_len < 4 ? max_len : 4;
  for (size_t i = 0; i < n; i++) id[i] = (uint8_t) (t >> (8 * i));
  return n;
}

int board_uart_read(uint8_t *buf, int len) { (void) buf; (void) len; return 0; }
int board_uart_write(void const *buf, int len) { (void) buf; return len; }

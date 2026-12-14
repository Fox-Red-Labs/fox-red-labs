/* GPIO driver on DriverLib: PA0. The input buffer stays on so the level of the output can be read back. */
#include "ti_msp_dl_config.h"
#include "../drv.h"
#define LED_PIN   DL_GPIO_PIN_0
#define LED_PINCM IOMUX_PINCM1
void gpio_init(void) {
  DL_GPIO_enablePower(GPIOA);                    /* no DL_GPIO_reset here: it would clear every pin of the port, the console's too */
  delay_cycles(16);
  DL_GPIO_initDigitalInputFeatures(LED_PINCM, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_NONE, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_clearPins(GPIOA, LED_PIN);
  DL_GPIO_enableOutput(GPIOA, LED_PIN);
}
void gpio_write(int level) { if (level) DL_GPIO_setPins(GPIOA, LED_PIN); else DL_GPIO_clearPins(GPIOA, LED_PIN); }
void gpio_toggle(void) { DL_GPIO_togglePins(GPIOA, LED_PIN); }
int gpio_read(void) { return DL_GPIO_readPins(GPIOA, LED_PIN) != 0; }

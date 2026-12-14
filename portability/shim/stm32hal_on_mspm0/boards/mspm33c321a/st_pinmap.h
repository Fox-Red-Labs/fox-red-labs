/* The pin map for ST's Nucleo examples on the LP-MSPM33C321A when they name the LED pin directly (PA5 on the NUCLEO-G071RB and NUCLEO-F411RE): PA5 becomes the LaunchPad kit's green LED, PC27.
   No header pin is driven. Build with -DFR_ST_PINMAP -I<this folder>; stm32_hal_mspm0.h includes it last. The same hook shape as the file cubemx/ioc2ti.py writes, for one pin. */
#ifndef FR_ST_PINMAP_H
#define FR_ST_PINMAP_H
static inline int fr_st_remap1(GPIO_TypeDef **port, uint32_t *mask) {
  if (*port == GPIOA && *mask == GPIO_PIN_5) { *port = GPIOC; *mask = GPIO_PIN_27; return 1; }
  return 0;
}
static inline int fr_st_init_split(GPIO_TypeDef *port, GPIO_InitTypeDef *in) {      /* a call with PA5 among other pins: PA5 goes to PC27, the rest continue as they are */
  if (port == GPIOA && (in->Pin & GPIO_PIN_5)) {
    GPIO_InitTypeDef c = *in; c.Pin = GPIO_PIN_27; HAL_GPIO_Init(GPIOC, &c);
    in->Pin &= ~GPIO_PIN_5; return in->Pin == 0;
  }
  return 0;
}
#endif

/* GPIO and EXTI on TI Drivers GPIO.
 * ST's port and pin become a DIO number: GPIOA pin n is DIO n, GPIOB pin n is DIO 16+n, and so on, with three fixed exceptions that
 * stand in for the Nucleo's own parts: PA5 is the LaunchPad kit's LED (FR_LED_DIO), PC13 and PB13 are its button (FR_BTN_DIO).
 * The TI Drivers GPIO index is the DIO number on these chips, so no table is needed beyond that rule.
 * Alternate-function modes are accepted with no effect: the pin of a UART, SPI or I2C belongs to the TI Drivers instance SysConfig set up. */

volatile uint32_t fr_exti_pending;
static uint32_t dio_odr;                    /* the level each output pin was last given (ST's ODR) */
static uint16_t dio_line[64];               /* ST EXTI line bit of an interrupt-enabled DIO */
static uint8_t  dio_trig[64];               /* 1 rising, 2 falling, 3 both */

int fr_dio(const GPIO_TypeDef *p, unsigned bit) {
  unsigned port = p ? p->n : 0u;
  if (port == 0u && bit == 5u) return FR_LED_DIO;
  if ((port == 2u && bit == 13u) || (port == 1u && bit == 13u)) return FR_BTN_DIO;
  unsigned d = port * 16u + bit;
  return d < FR_DIO_COUNT ? (int)d : -1;
}

static void exti_cb(uint_least8_t dio) {
  uint16_t line = dio_line[dio];
  if (!line) return;
  fr_exti_pending |= line;
  uint8_t tr = dio_trig[dio];
  if (tr == 3u) { if (GPIO_read(dio)) HAL_GPIO_EXTI_Rising_Callback(line); else HAL_GPIO_EXTI_Falling_Callback(line); }
  else if (tr == 1u) HAL_GPIO_EXTI_Rising_Callback(line);
  else HAL_GPIO_EXTI_Falling_Callback(line);
  HAL_GPIO_EXTI_Callback(line);
  fr_exti_pending &= ~(uint32_t)line;
}
__weak void HAL_GPIO_EXTI_Callback(uint16_t pin) { (void)pin; }
__weak void HAL_GPIO_EXTI_Rising_Callback(uint16_t pin) { (void)pin; }
__weak void HAL_GPIO_EXTI_Falling_Callback(uint16_t pin) { (void)pin; }
void HAL_GPIO_EXTI_IRQHandler(uint16_t pin) { (void)pin; }      /* ST's _it.c calls this: the TI Drivers GPIO interrupt already ran the callbacks */

void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *in) {
  uint32_t mode = in->Mode & 0xFFu, it = in->Mode & 0x300000u;      /* ST's bits: 20 rising, 21 falling */
  for (unsigned b = 0; b < 16u; b++) {
    if (!(in->Pin & (1u << b))) continue;
    int d = fr_dio(port, b); if (d < 0) continue;
    uint32_t cfg;
    if (mode == GPIO_MODE_AF_PP || mode == GPIO_MODE_AF_OD) continue;             /* the TI Drivers instance owns the pin */
    if (it) {                                                                       /* GPIO_MODE_IT_*: an input with an edge interrupt */
      uint32_t edge = it == 0x100000u ? GPIO_CFG_IN_INT_RISING : it == 0x200000u ? GPIO_CFG_IN_INT_FALLING : GPIO_CFG_IN_INT_BOTH_EDGES;
      cfg = (in->Pull == GPIO_PULLUP ? GPIO_CFG_IN_PU : in->Pull == GPIO_PULLDOWN ? GPIO_CFG_IN_PD : GPIO_CFG_INPUT) | edge;
      dio_line[d] = (uint16_t)(1u << b); dio_trig[d] = (uint8_t)(it >> 20);
      GPIO_setConfig(d, cfg); GPIO_setCallback(d, exti_cb); GPIO_enableInt(d);
      continue;
    }
    if (mode == GPIO_MODE_OUTPUT_PP || mode == GPIO_MODE_OUTPUT_OD) {
      uint32_t lvl = (dio_odr >> d) & 1u ? GPIO_CFG_OUT_HIGH : GPIO_CFG_OUT_LOW;
      cfg = (mode == GPIO_MODE_OUTPUT_OD ? (in->Pull == GPIO_PULLUP ? GPIO_CFG_OUT_OD_PU : GPIO_CFG_OUT_OD_NOPULL) : GPIO_CFG_OUT_STD) | lvl;
    } else if (mode == GPIO_MODE_ANALOG) {
      cfg = GPIO_CFG_NO_DIR;
    } else {
      cfg = in->Pull == GPIO_PULLUP ? GPIO_CFG_IN_PU : in->Pull == GPIO_PULLDOWN ? GPIO_CFG_IN_PD : GPIO_CFG_INPUT;
    }
    GPIO_disableInt(d); dio_line[d] = 0;
    GPIO_setConfig(d, cfg);
  }
}
void HAL_GPIO_DeInit(GPIO_TypeDef *port, uint32_t pin) {
  for (unsigned b = 0; b < 16u; b++) {
    if (!(pin & (1u << b))) continue;
    int d = fr_dio(port, b); if (d < 0) continue;
    GPIO_disableInt(d); dio_line[d] = 0; GPIO_setConfig(d, GPIO_CFG_INPUT);
  }
}
#ifdef FR_TRACE_GPIO
void fr_gtrace(const char *op, GPIO_TypeDef *port, uint32_t pin);
#define GTRACE(op, port, pin) fr_gtrace(op, port, pin)
#else
#define GTRACE(op, port, pin) ((void)0)
#endif
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint32_t pin, GPIO_PinState s) {
  for (unsigned b = 0; b < 16u; b++) {
    if (!(pin & (1u << b))) continue;
    int d = fr_dio(port, b); if (d < 0) continue;
    if (s) dio_odr |= 1u << d; else dio_odr &= ~(1u << d);
    GPIO_write(d, s ? 1u : 0u);
  }
  GTRACE("GPIO_Write", port, pin);
}
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint32_t pin) {
  for (unsigned b = 0; b < 16u; b++) {
    if (!(pin & (1u << b))) continue;
    int d = fr_dio(port, b); if (d < 0) return GPIO_PIN_RESET;
    return GPIO_read(d) ? GPIO_PIN_SET : GPIO_PIN_RESET;
  }
  return GPIO_PIN_RESET;
}
void HAL_GPIO_TogglePin(GPIO_TypeDef *port, uint32_t pin) {
  for (unsigned b = 0; b < 16u; b++) {
    if (!(pin & (1u << b))) continue;
    int d = fr_dio(port, b); if (d < 0) continue;
    dio_odr ^= 1u << d; GPIO_toggle(d);
  }
  GTRACE("GPIO_Toggle", port, pin);
}
/* Arms the edge callback of one DIO as ST EXTI line `bit` (rising); the test and programs that configured the pin through the TI Drivers use it. */
void fr_exti_arm(int dio, unsigned bit) { dio_line[dio] = (uint16_t)(1u << bit); dio_trig[dio] = 1u; GPIO_setCallback(dio, exti_cb); GPIO_enableInt(dio); }

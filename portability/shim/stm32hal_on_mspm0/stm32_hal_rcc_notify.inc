/* After a clock switch: re-derive what depends on the clock for the peripherals that are open. Included at the end of stm32_hal_mspm0.c
 * (it needs that file's statics). before = 1: let a byte on the wire finish before the clock moves; before = 0: the new clock is running. */
void fr_clk_notify_peripherals(int before) {
  if (before) {
    for (unsigned i = 0; i < sizeof g_uart / sizeof g_uart[0]; i++)
      if (g_uart[i]) { uint32_t g = 0; while (DL_UART_Main_isBusy(FR_DLUART(g_uart[i]->Instance)) && ++g < 3000000u) { } }
    return;
  }
  for (unsigned i = 0; i < sizeof g_uart / sizeof g_uart[0]; i++) {            /* baud: the bit rate stays, the divisor follows ULPCLK */
    UART_HandleTypeDef *h = g_uart[i];
    if (!h) continue;
    uint32_t baud = h->Init.BaudRate ? h->Init.BaudRate : 115200u;
    uint32_t x = (FR_UARTCLK_HZ(h->Instance) * 4u + baud / 2u) / baud;
    __typeof__(FR_DLUART(h->Instance)) u = FR_DLUART(h->Instance);
    DL_UART_Main_disable(u); DL_UART_Main_setBaudRateDivisor(u, x >> 6, x & 63u); DL_UART_Main_enable(u);
  }
  for (unsigned i = 0; i < sizeof g_tim / sizeof g_tim[0]; i++) {              /* timers: ST's time on the new timer clock */
    TIM_HandleTypeDef *h = g_tim[i];
    if (!h || !h->State) continue;
    tim_clock(h); DL_Timer_setLoadValue(h->Instance, h->fr_period);
  }
#if FR_HAS_I2C
  if (fr_trk_i2c) {
    I2C_HandleTypeDef *h = (I2C_HandleTypeDef *)fr_trk_i2c;
#ifdef __MSPM0G5187__
    UNICOMM_Inst_Regs *u = fr_uc(h->Instance);
    DL_I2CC_disable(u); DL_I2CC_setTimerPeriod(u, (uint8_t)fr_clk_i2c_tpr(h->Init.ClockSpeed, h->Init.Timing)); DL_I2CC_enable(u);
#else
    I2C_Regs *u = h->Instance;
    DL_I2C_disableController(u); DL_I2C_setTimerPeriod(u, (uint8_t)fr_clk_i2c_tpr(h->Init.ClockSpeed, h->Init.Timing)); DL_I2C_enableController(u);
#endif
  }
#endif
#if FR_HAS_SPI
  if (fr_trk_spi) {
    SPI_HandleTypeDef *h = (SPI_HandleTypeDef *)fr_trk_spi;
#ifdef __MSPM0G5187__
    UNICOMM_Inst_Regs *s = fr_uc(h->Instance);
#else
    SPI_Regs *s = FR_DLSPI(h->Instance);
#endif
        DL_SPI_disable(s); DL_SPI_setBitRateSerialClockDivider(s, fr_clk_spi_scr(h->Init.BaudRatePrescaler)); DL_SPI_enable(s);
  }
#endif
}

/* I2C controller and SPI controller on the UNICOMM blocks of the LP-MSPM0G5187, included by stm32_hal_mspm0.c.
   ST's I2C1 to I2C4 are UC1 (PA8 SDA on PINCM19, PA9 SCL on PINCM20); ST's SPI1 to SPI4 are UC3 (PB9 SCLK, PB8 PICO, PB7 POCI).
   Trace and test options (all off by default): -DFR_TRACE_I2C prints one line per I2C transfer, -DFR_SPI_INTERNAL_LOOPBACK joins
   the SPI block's output to its input inside the chip, so an ST controller example sees its own bytes without a wire. */
#ifdef FR_TRACE_I2C
#include <stdio.h>
/* the console's printf drops its numbers, so snprintf formats the line and printf writes it whole */
static void i2c_trace(const char *k, uint16_t a, uint16_t n, int s, uint32_t e) { char b[96]; snprintf(b, sizeof b, "I2C %s addr=0x%03X len=%u status=%d err=%u t=%u\r\n", k, (unsigned)a, (unsigned)n, s, (unsigned)e, (unsigned)uwTick); printf(b); }
#define I2CTRACE(k, a, n, s, e) i2c_trace(k, a, n, s, e)
#else
#define I2CTRACE(k, a, n, s, e) ((void)0)
#endif
__attribute__((weak)) void FR_I2C_PollHook(void) { }   /* a test may sample the pads here, from the wait loop of a transfer */
#ifdef FR_ST_ROUTES   /* a pin map: the handle's address is the routed block's own (st_pinmap.h, one UNICOMM block per ST instance) */
static UNICOMM_Inst_Regs *fr_uc(const void *inst) { return fr_uc_block((uintptr_t)inst); }   /* DriverLib's UCx are instance tables in flash, not the block address: st_pinmap.h looks the table up */
#else
static UNICOMM_Inst_Regs *fr_uc(const void *inst) { return (uintptr_t)inst == (uintptr_t)UC3_BASE ? UC3 : UC1; }
#endif

/* DL_xxx_enablePower sets the block's mode (UART, SPI, I2C) in the same breath as it powers the block. At a CPU clock above 32 MHz (ULPCLK is then half of it) the mode write
   can land before the block takes writes and is lost: the block stays a UART and every SPI or I2C register reads 0 and ignores writes (measured on the LP-MSPM0G5187
   after ST's 64 MHz set-up: logs/mspm0g5187/selftest_clock-run*.log C10, divider register 0). Set the mode again after the power-up delay and read it back, bounded. */
static int fr_uc_mode(UNICOMM_Inst_Regs *u, DL_UNICOMM_IP_MODE_SEL m) {
  if (u->fixedMode) return 1;                              /* a block with one function (UC2 is SPI only) has no mode register to set */
  for (uint32_t k = 0; k < 64u; k++) { delay_cycles(32); DL_UNICOMM_setIPMode(u, m); if (DL_UNICOMM_getIPMode(u) == m) return 1; }
  return 0;
}

/* ---- I2C ---- */
HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *h) {
#ifdef FR_ST_ROUTES
  const fr_st_route_t *rt = h ? fr_st_route(fr_st_i2c_routes, h->Instance) : 0;
  if (!rt) return HAL_ERROR;                                                     /* not an I2C the project's pin map routes */
  UNICOMM_Inst_Regs *u = fr_uc(h->Instance);
  HAL_I2C_MspInit(h);
  DL_I2CC_reset(u); DL_I2CC_enablePower(u); delay_cycles(FR_PWREN_CYCLES); if (!fr_uc_mode(u, DL_UNICOMM_I2C_CONTROLLER)) return HAL_ERROR;
  for (int k = 0; k < 2; k++) {                                                  /* SDA, SCL: open drain with the pad's pull-up, as below */
    DL_GPIO_initPeripheralInputFunctionFeatures(rt->cm[k], rt->pf[k], DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
    DL_GPIO_enableHiZ(rt->cm[k]);
  }
#else
  if (!h || (uintptr_t)h->Instance != (uintptr_t)UC1_BASE) return HAL_ERROR;     /* only UC1's pins are routed */
  UNICOMM_Inst_Regs *u = fr_uc(h->Instance);
  HAL_I2C_MspInit(h);
  DL_I2CC_reset(u); DL_I2CC_enablePower(u); delay_cycles(FR_PWREN_CYCLES); if (!fr_uc_mode(u, DL_UNICOMM_I2C_CONTROLLER)) return HAL_ERROR;
  DL_GPIO_initPeripheralInputFunctionFeatures(IOMUX_PINCM19, IOMUX_PINCM19_PF_UC1_SDA, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_initPeripheralInputFunctionFeatures(IOMUX_PINCM20, IOMUX_PINCM20_PF_UC1_SCL, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_enableHiZ(IOMUX_PINCM19); DL_GPIO_enableHiZ(IOMUX_PINCM20);
#endif
  static DL_I2CC_ClockConfig cc = { .clockSel = DL_I2CC_CLOCK_BUSCLK, .divideRatio = DL_I2CC_CLOCK_DIVIDE_1 };
  DL_I2CC_setClockConfig(u, &cc);
  DL_I2CC_resetTransfer(u);
  DL_I2CC_setTimerPeriod(u, (uint8_t)fr_clk_i2c_tpr(h->Init.ClockSpeed, h->Init.Timing));   /* ST's ClockSpeed, or its Timing word decoded to a bus speed */
  fr_trk_i2c = h;
  DL_I2CC_setAddressingMode(u, h->Init.AddressingMode == I2C_ADDRESSINGMODE_10BIT ? DL_I2CC_ADDRESSING_MODE_10_BIT : DL_I2CC_ADDRESSING_MODE_7_BIT);
  DL_I2CC_setTXFIFOThreshold(u, DL_I2CC_TX_FIFO_LEVEL_EMPTY);
  DL_I2CC_setRXFIFOThreshold(u, DL_I2CC_RX_FIFO_LEVEL_ONE_ENTRY);
  DL_I2CC_enableClockStretching(u);
  DL_I2CC_enable(u);
  h->ErrorCode = 0; h->State = HAL_I2C_STATE_READY;
  return HAL_OK;
}
#define I2C_FAIL (DL_I2CC_INTERRUPT_NACK | DL_I2CC_INTERRUPT_ARBITRATION_LOST)
/* ST passes the 7-bit address shifted left by one; in 10-bit mode it passes the 10-bit address as it is */
static uint32_t i2c_addr(I2C_HandleTypeDef *h, uint16_t a) { return h->Init.AddressingMode == I2C_ADDRESSINGMODE_10BIT ? (uint32_t)(a & 0x3FFu) : (uint32_t)(a >> 1); }
static HAL_StatusTypeDef i2c_finish(UNICOMM_Inst_Regs *u, uint32_t t0, uint32_t to, int stop) {
  if (stop) while (DL_I2CC_getStatus(u) & DL_I2CC_STATUS_BUSY_BUS) if (timed_out(t0, to)) return HAL_TIMEOUT;
  return HAL_OK;
}
static HAL_StatusTypeDef i2c_write(I2C_HandleTypeDef *h, uint32_t a7, const uint8_t *d, uint16_t n, int stop, uint32_t t0, uint32_t to) {
  UNICOMM_Inst_Regs *u = fr_uc(h->Instance); uint16_t sent = 0;
  while (DL_I2CC_getStatus(u) & DL_I2CC_STATUS_BUSY_BUS) if (timed_out(t0, to)) return HAL_TIMEOUT;
  DL_I2CC_clearInterruptStatus(u, 0xFFFFFFFFu);
  DL_I2CC_flushTXFIFO(u);
  if (n) sent = DL_I2CC_fillTXFIFO(u, (uint8_t *)d, n);
  DL_I2CC_startTransferAdvanced(u, a7, DL_I2CC_DIRECTION_TX, n, DL_I2CC_START_ENABLE, stop ? DL_I2CC_STOP_ENABLE : DL_I2CC_STOP_DISABLE, DL_I2CC_ACK_DISABLE);   /* ACK stays set in CTR and startTransfer does not clear it: with ENABLE the next read acknowledges its last byte and the target holds SDA low */
  for (;;) {
    FR_I2C_PollHook();
    uint32_t r = DL_I2CC_getRawInterruptStatus(u, 0xFFFFFFFFu);
    if (r & I2C_FAIL) { h->ErrorCode = HAL_I2C_ERROR_AF; DL_I2CC_flushTXFIFO(u); i2c_finish(u, uwTick, 20, stop); return HAL_ERROR; }
    if (n && (r & DL_I2CC_INTERRUPT_TX_DONE)) break;
    if (!n && !(DL_I2CC_getStatus(u) & (DL_I2CC_STATUS_BUSY | DL_I2CC_STATUS_BUSY_BUS)) && (r & (DL_I2CC_INTERRUPT_STOP | DL_I2CC_INTERRUPT_TX_DONE))) break;
    if (sent < n) sent += DL_I2CC_fillTXFIFO(u, (uint8_t *)&d[sent], n - sent);
    if (timed_out(t0, to)) { h->ErrorCode = HAL_I2C_ERROR_TIMEOUT; return HAL_TIMEOUT; }
  }
  return i2c_finish(u, t0, to, stop);
}
static HAL_StatusTypeDef i2c_read(I2C_HandleTypeDef *h, uint32_t a7, uint8_t *d, uint16_t n, uint32_t t0, uint32_t to) {
  UNICOMM_Inst_Regs *u = fr_uc(h->Instance); uint16_t got = 0;
  DL_I2CC_clearInterruptStatus(u, 0xFFFFFFFFu);
  DL_I2CC_flushRXFIFO(u);
  DL_I2CC_startTransfer(u, a7, DL_I2CC_DIRECTION_RX, n);
  while (got < n) {
    if (DL_I2CC_getRawInterruptStatus(u, I2C_FAIL)) { h->ErrorCode = HAL_I2C_ERROR_AF; i2c_finish(u, uwTick, 20, 1); return HAL_ERROR; }
    if (!DL_I2CC_isRXFIFOEmpty(u)) d[got++] = DL_I2CC_receiveData(u);
    else if (timed_out(t0, to)) { h->ErrorCode = HAL_I2C_ERROR_TIMEOUT; return HAL_TIMEOUT; }
  }
  return i2c_finish(u, t0, to, 1);
}
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t to) {
  h->ErrorCode = 0; HAL_StatusTypeDef s = i2c_write(h, i2c_addr(h, a), d, n, 1, uwTick, to);
  I2CTRACE("TX", a, n, (int)s, h->ErrorCode); return s;
}
HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t to) {
  h->ErrorCode = 0; HAL_StatusTypeDef s = i2c_read(h, i2c_addr(h, a), d, n, uwTick, to);
  I2CTRACE("RX", a, n, (int)s, h->ErrorCode); return s;
}
static uint16_t memaddr(uint8_t *b, uint16_t mem, uint16_t sz) { if (sz == 2) { b[0] = mem >> 8; b[1] = mem & 0xFF; return 2; } b[0] = mem & 0xFF; return 1; }
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *h, uint16_t a, uint16_t mem, uint16_t sz, uint8_t *d, uint16_t n, uint32_t to) {
  uint8_t buf[2 + 256]; if (!d || !n || n > 256) return HAL_ERROR;      /* one burst: address bytes then data; ST: a NULL buffer or length 0 is HAL_ERROR */
  uint16_t k = memaddr(buf, mem, sz); memcpy(buf + k, d, n);
  h->ErrorCode = 0; return i2c_write(h, i2c_addr(h, a), buf, k + n, 1, uwTick, to);
}
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h, uint16_t a, uint16_t mem, uint16_t sz, uint8_t *d, uint16_t n, uint32_t to) {
  uint8_t buf[2]; uint16_t k = memaddr(buf, mem, sz); uint32_t t0 = uwTick;
  if (!d || !n) return HAL_ERROR;
  h->ErrorCode = 0;
  HAL_StatusTypeDef s = i2c_write(h, i2c_addr(h, a), buf, k, 0, t0, to);   /* no STOP: the read starts with a repeated start */
  if (s != HAL_OK) return s;
  return i2c_read(h, i2c_addr(h, a), d, n, t0, to);
}
HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *h, uint16_t a, uint32_t trials, uint32_t to) {
  for (uint32_t t = 0; t < trials; t++) { h->ErrorCode = 0; if (i2c_write(h, i2c_addr(h, a), 0, 0, 1, uwTick, to) == HAL_OK) return HAL_OK; }   /* address only: no byte reaches the device */
  return HAL_ERROR;
}

/* ---- SPI ---- */
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef *h) {
#ifdef FR_ST_ROUTES
  const fr_st_route_t *rt = h ? fr_st_route(fr_st_spi_routes, h->Instance) : 0;
  if (!rt) return HAL_ERROR;                                                     /* not an SPI the project's pin map routes */
  UNICOMM_Inst_Regs *s = fr_uc(h->Instance);
  HAL_SPI_MspInit(h);
  DL_SPI_reset(s); DL_SPI_enablePower(s); delay_cycles(FR_PWREN_CYCLES); if (!fr_uc_mode(s, DL_UNICOMM_SPI)) return HAL_ERROR;
  DL_GPIO_initPeripheralOutputFunction(rt->cm[0], rt->pf[0]);                    /* SCLK, PICO, POCI; chip select stays a GPIO */
  DL_GPIO_initPeripheralOutputFunction(rt->cm[1], rt->pf[1]);
  DL_GPIO_initPeripheralInputFunction(rt->cm[2], rt->pf[2]);
#else
  if (!h || (uintptr_t)h->Instance != (uintptr_t)UC3_BASE) return HAL_ERROR;     /* routed: PB9 SCLK, PB8 PICO, PB7 POCI; chip select stays a GPIO */
  UNICOMM_Inst_Regs *s = fr_uc(h->Instance);
  HAL_SPI_MspInit(h);
  DL_SPI_reset(s); DL_SPI_enablePower(s); delay_cycles(FR_PWREN_CYCLES); if (!fr_uc_mode(s, DL_UNICOMM_SPI)) return HAL_ERROR;
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM26, IOMUX_PINCM26_PF_UC3_SCLK);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM25, IOMUX_PINCM25_PF_UC3_PICO);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM24, IOMUX_PINCM24_PF_UC3_POCI);
#endif
  static DL_SPI_ClockConfig cc = { .clockSel = DL_SPI_CLOCK_BUSCLK, .divideRatio = DL_SPI_CLOCK_DIVIDE_RATIO_1 };
  DL_SPI_setClockConfig(s, &cc);
  DL_SPI_Config c = { .mode = DL_SPI_MODE_CONTROLLER, .frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL0_PHA0, .parity = DL_SPI_PARITY_NONE,
                      .dataSize = DL_SPI_DATA_SIZE_8, .bitOrder = h->Init.FirstBit ? DL_SPI_BIT_ORDER_LSB_FIRST : DL_SPI_BIT_ORDER_MSB_FIRST, .chipSelectPin = DL_SPI_CHIP_SELECT_0 };
  if (h->Init.CLKPolarity == 0 && h->Init.CLKPhase == 1) c.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL0_PHA1;
  if (h->Init.CLKPolarity == 1 && h->Init.CLKPhase == 0) c.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL1_PHA0;
  if (h->Init.CLKPolarity == 1 && h->Init.CLKPhase == 1) c.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL1_PHA1;
  DL_SPI_init(s, &c);
  DL_SPI_setBitRateSerialClockDivider(s, fr_clk_spi_scr(h->Init.BaudRatePrescaler));    /* f = ULPCLK / (2 * (SCR + 1)): ST's bit rate (its bus clock over its prescaler) on this chip's clock */
  fr_trk_spi = h;
#ifdef FR_SPI_INTERNAL_LOOPBACK
  DL_SPI_enableLoopbackMode(s);
#endif
  DL_SPI_enable(s);
  h->ErrorCode = 0; h->State = HAL_SPI_STATE_READY;
  return HAL_OK;
}
HAL_StatusTypeDef fr_spi_xfer(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n, uint32_t to) {   /* the public calls check their arguments (stm32_hal_mspm0.c) */
  UNICOMM_Inst_Regs *s = fr_uc(h->Instance); uint32_t t0 = uwTick;
  for (uint16_t k = 0; k < n; k++) {
    DL_SPI_transmitData8(s, tx ? tx[k] : 0xFFu);
    while (DL_SPI_isRXFIFOEmpty(s)) if (timed_out(t0, to)) return HAL_TIMEOUT;
    uint8_t b = DL_SPI_receiveData8(s); if (rx) rx[k] = b;
  }
  while (DL_SPI_isBusy(s)) if (timed_out(t0, to)) return HAL_TIMEOUT;
  return HAL_OK;
}

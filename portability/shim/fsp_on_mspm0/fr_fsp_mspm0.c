/* Renesas FSP driver API on MSPM0 DriverLib: implementation for the LP-MSPM0G3507. See fr_fsp_mspm0.h. */
#include "fr_fsp_mspm0.h"

fsp_err_t R_FSP_VersionGet(fsp_pack_version_t *p) { p->version_id = 0; p->version_id_b.major = 0; p->version_id_b.minor = 1; return FSP_SUCCESS; }  /* shim version, not an FSP release */
void R_BSP_SoftwareDelay(uint32_t d, bsp_delay_units_t u) {
  if (u == BSP_DELAY_UNITS_MICROSECONDS) fr_delay_us(d);
  else if (u == BSP_DELAY_UNITS_MILLISECONDS) fr_delay_ms(d);
  else { while (d--) fr_delay_ms(1000); }
}
__attribute__((weak)) void R_BSP_WarmStart(bsp_warm_start_event_t event) { (void)event; }

/* ================= r_ioport ================= */
/* RA port and pin to GPIO: ports 0 to 3 are PA0-15, PA16-31, PB0-15, PB16-31; ports 4 and up repeat the order */
static GPIO_Regs *pin_port(bsp_io_port_pin_t p) { return ((((unsigned)p >> 8) & 3u) < 2u) ? GPIOA : GPIOB; }
static int pin_num(bsp_io_port_pin_t p) { return (int)((((unsigned)p >> 8) & 1u) * 16u + ((unsigned)p & 15u)); }
fsp_err_t R_IOPORT_PinCfg(ioport_ctrl_t *const c, bsp_io_port_pin_t pin, uint32_t cfg) {
  (void)c; GPIO_Regs *g = pin_port(pin); int n = pin_num(pin);
  if (fr_pincm(g, n) < 0) return FSP_ERR_INVALID_ARGUMENT;
  if (cfg & IOPORT_CFG_PORT_DIRECTION_OUTPUT) fr_gpio_out(g, n, (cfg & IOPORT_CFG_PORT_OUTPUT_HIGH) != 0);
  else fr_gpio_in(g, n, (cfg & IOPORT_CFG_PULLUP_ENABLE) ? 1 : 0);
  return FSP_SUCCESS;
}
fsp_err_t R_IOPORT_PinsCfg(ioport_ctrl_t *const c, const ioport_cfg_t *p) {
  for (uint16_t i = 0; i < p->number_of_pins; i++) { fsp_err_t e = R_IOPORT_PinCfg(c, p->p_pin_cfg_data[i].pin, p->p_pin_cfg_data[i].pin_cfg); if (e) return e; }
  return FSP_SUCCESS;
}
fsp_err_t R_IOPORT_Open(ioport_ctrl_t *const c, const ioport_cfg_t *p) {
  ioport_instance_ctrl_t *x = c; if (!x || !p) return FSP_ERR_ASSERTION;
  if (x->open) return FSP_ERR_ALREADY_OPEN;
  fr_core_init(); x->open = 1; x->p_cfg = p; return R_IOPORT_PinsCfg(c, p);
}
fsp_err_t R_IOPORT_Close(ioport_ctrl_t *const c) { ioport_instance_ctrl_t *x = c; x->open = 0; return FSP_SUCCESS; }
fsp_err_t R_IOPORT_PinWrite(ioport_ctrl_t *const c, bsp_io_port_pin_t pin, bsp_io_level_t l) {
  (void)c; if (fr_pincm(pin_port(pin), pin_num(pin)) < 0) return FSP_ERR_INVALID_ARGUMENT;
  if (l) DL_GPIO_setPins(pin_port(pin), 1u << pin_num(pin)); else DL_GPIO_clearPins(pin_port(pin), 1u << pin_num(pin));
  return FSP_SUCCESS;
}
fsp_err_t R_IOPORT_PinRead(ioport_ctrl_t *const c, bsp_io_port_pin_t pin, bsp_io_level_t *v) {
  (void)c; if (!v) return FSP_ERR_ASSERTION;
  *v = DL_GPIO_readPins(pin_port(pin), 1u << pin_num(pin)) ? BSP_IO_LEVEL_HIGH : BSP_IO_LEVEL_LOW; return FSP_SUCCESS;
}
fsp_err_t R_IOPORT_PortRead(ioport_ctrl_t *const c, bsp_io_port_t port, ioport_size_t *v) {
  (void)c; GPIO_Regs *g = ((port >> 8) & 3u) < 2u ? GPIOA : GPIOB; uint32_t all = DL_GPIO_readPins(g, 0xFFFFFFFFu);
  *v = ((port >> 8) & 1u) ? all >> 16 : all & 0xFFFFu; return FSP_SUCCESS;
}
fsp_err_t R_IOPORT_PortWrite(ioport_ctrl_t *const c, bsp_io_port_t port, ioport_size_t val, ioport_size_t mask) {
  (void)c; GPIO_Regs *g = ((port >> 8) & 3u) < 2u ? GPIOA : GPIOB; int sh = ((port >> 8) & 1u) ? 16 : 0;
  uint32_t m = (mask & 0xFFFFu) << sh; DL_GPIO_clearPins(g, m & ~(val << sh)); DL_GPIO_setPins(g, m & (val << sh)); return FSP_SUCCESS;
}
fsp_err_t R_IOPORT_PortDirectionSet(ioport_ctrl_t *const c, bsp_io_port_t port, ioport_size_t dir, ioport_size_t mask) {
  (void)c; GPIO_Regs *g = ((port >> 8) & 3u) < 2u ? GPIOA : GPIOB; int sh = ((port >> 8) & 1u) ? 16 : 0;
  for (int i = 0; i < 16; i++) if ((mask >> i) & 1u) { if ((dir >> i) & 1u) fr_gpio_out(g, i + sh, 0); else fr_gpio_in(g, i + sh, 0); }
  return FSP_SUCCESS;
}

/* ================= r_sci_uart (UART0) ================= */
static sci_uart_instance_ctrl_t *g_su;
static void su_cb(sci_uart_instance_ctrl_t *x, uart_event_t ev, uint32_t data) {
  if (!x->p_callback) return;
  uart_callback_args_t a = { .channel = x->p_cfg->channel, .event = ev, .data = data, .p_context = x->p_context }; x->p_callback(&a);
}
fsp_err_t R_SCI_UART_Open(uart_ctrl_t *const c, uart_cfg_t const *const cfg) {
  sci_uart_instance_ctrl_t *x = c; if (!x || !cfg) return FSP_ERR_ASSERTION;
  if (x->open) return FSP_ERR_ALREADY_OPEN; if (cfg->channel != 0) return FSP_ERR_INVALID_CHANNEL;
  const sci_uart_extended_cfg_t *e = cfg->p_extend;
  fr_core_init();
  fr_uart_cfg_t k = { .baud = e && e->p_baud_setting ? e->p_baud_setting->baud_bps : 115200u,
                      .parity = cfg->parity == UART_PARITY_EVEN ? 1 : cfg->parity == UART_PARITY_ODD ? 2 : 0, .two_stop = cfg->stop_bits == UART_STOP_BITS_2,
                      .bits7 = cfg->data_bits == UART_DATA_BITS_7,
#ifdef FR_UART_LOOPBACK
                      .loopback = 1,
#endif
  };
  memset(x, 0, sizeof *x); x->p_cfg = cfg; x->p_callback = cfg->p_callback; x->p_context = cfg->p_context;
  fr_uart0_init(&k);
  DL_UART_Main_clearInterruptStatus(UART0, 0xFFFFFFFFu);
  DL_UART_Main_enableInterrupt(UART0, DL_UART_MAIN_INTERRUPT_RX);        /* bytes outside a read arrive as UART_EVENT_RX_CHAR */
  NVIC_EnableIRQ(UART0_INT_IRQn);
  x->open = 1; g_su = x; return FSP_SUCCESS;
}
fsp_err_t R_SCI_UART_Write(uart_ctrl_t *const c, uint8_t const *const s, uint32_t const n) {
  sci_uart_instance_ctrl_t *x = c; if (!x || !s || !n) return FSP_ERR_ASSERTION; if (!x->open) return FSP_ERR_NOT_OPEN;
  if (x->tx_left) return FSP_ERR_IN_USE;
  x->p_tx = s; x->tx_left = n;
  /* the TX interrupt follows the FIFO draining below its level: it does not fire for an FIFO that is already empty, so fill it first */
  while (x->tx_left && !DL_UART_Main_isTXFIFOFull(UART0)) { DL_UART_Main_transmitData(UART0, *x->p_tx++); x->tx_left--; }
  DL_UART_Main_enableInterrupt(UART0, x->tx_left ? DL_UART_MAIN_INTERRUPT_TX : DL_UART_MAIN_INTERRUPT_EOT_DONE);
  return FSP_SUCCESS;
}
fsp_err_t R_SCI_UART_Read(uart_ctrl_t *const c, uint8_t *const d, uint32_t const n) {
  sci_uart_instance_ctrl_t *x = c; if (!x || !d || !n) return FSP_ERR_ASSERTION; if (!x->open) return FSP_ERR_NOT_OPEN;
  if (x->rx_left) return FSP_ERR_IN_USE; x->p_rx = d; x->rx_left = n; return FSP_SUCCESS;
}
fsp_err_t R_SCI_UART_BaudSet(uart_ctrl_t *const c, void const *const b) {
  sci_uart_instance_ctrl_t *x = c; const baud_setting_t *bs = b; if (!x->open) return FSP_ERR_NOT_OPEN; if (!bs) return FSP_ERR_ASSERTION;
  uint32_t k = (FR_CPUCLK_HZ * 4u + bs->baud_bps / 2u) / bs->baud_bps;
  DL_UART_Main_disable(UART0); DL_UART_Main_setBaudRateDivisor(UART0, k >> 6, k & 63u); DL_UART_Main_enable(UART0); return FSP_SUCCESS;
}
fsp_err_t R_SCI_UART_InfoGet(uart_ctrl_t *const c, uart_info_t *const i) { (void)c; i->write_bytes_max = 0xFFFFFFFFu; i->read_bytes_max = 0xFFFFFFFFu; return FSP_SUCCESS; }
fsp_err_t R_SCI_UART_Abort(uart_ctrl_t *const c, uart_dir_t d) {
  sci_uart_instance_ctrl_t *x = c;
  if (d & UART_DIR_TX) { DL_UART_Main_disableInterrupt(UART0, DL_UART_MAIN_INTERRUPT_TX); x->tx_left = 0; }
  if (d & UART_DIR_RX) x->rx_left = 0;
  return FSP_SUCCESS;
}
fsp_err_t R_SCI_UART_CallbackSet(uart_ctrl_t *const c, void (*cb)(uart_callback_args_t *), void *const ctx, uart_callback_args_t *const mem) {
  sci_uart_instance_ctrl_t *x = c; (void)mem; x->p_callback = cb; x->p_context = ctx; return FSP_SUCCESS;
}
fsp_err_t R_SCI_UART_Close(uart_ctrl_t *const c) {
  sci_uart_instance_ctrl_t *x = c; if (!x || !x->open) return FSP_ERR_NOT_OPEN;
  DL_UART_Main_disableInterrupt(UART0, 0xFFFFFFFFu); NVIC_DisableIRQ(UART0_INT_IRQn); DL_UART_Main_disable(UART0); x->open = 0; g_su = 0; return FSP_SUCCESS;
}
const uart_api_t g_uart_on_sci_uart = { R_SCI_UART_Open, R_SCI_UART_Read, R_SCI_UART_Write, R_SCI_UART_BaudSet, R_SCI_UART_InfoGet, R_SCI_UART_Abort, R_SCI_UART_CallbackSet, R_SCI_UART_Close };
void UART0_IRQHandler(void) {
  sci_uart_instance_ctrl_t *x = g_su; if (!x) { DL_UART_Main_clearInterruptStatus(UART0, 0xFFFFFFFFu); return; }
  switch (DL_UART_Main_getPendingInterrupt(UART0)) {
    case DL_UART_MAIN_IIDX_TX:
      while (x->tx_left && !DL_UART_Main_isTXFIFOFull(UART0)) { DL_UART_Main_transmitData(UART0, *x->p_tx++); x->tx_left--; }
      if (!x->tx_left) { DL_UART_Main_disableInterrupt(UART0, DL_UART_MAIN_INTERRUPT_TX); DL_UART_Main_enableInterrupt(UART0, DL_UART_MAIN_INTERRUPT_EOT_DONE); }
      break;
    case DL_UART_MAIN_IIDX_EOT_DONE:
      DL_UART_Main_disableInterrupt(UART0, DL_UART_MAIN_INTERRUPT_EOT_DONE); su_cb(x, UART_EVENT_TX_COMPLETE, 0); break;
    case DL_UART_MAIN_IIDX_RX:
      while (!DL_UART_Main_isRXFIFOEmpty(UART0)) {
        uint8_t b = DL_UART_Main_receiveData(UART0);
        if (x->rx_left) { *x->p_rx++ = b; if (!--x->rx_left) su_cb(x, UART_EVENT_RX_COMPLETE, 0); }
        else su_cb(x, UART_EVENT_RX_CHAR, b);
      }
      break;
    default: break;
  }
}

/* ================= r_sci_spi and r_spi (SPI1, controller) ================= */
static void spi_cb(spi_instance_ctrl_t *x, spi_event_t ev) {
  if (!x->p_cfg->p_callback) return;
  spi_callback_args_t a = { .channel = x->p_cfg->channel, .event = ev, .p_context = x->p_cfg->p_context }; x->p_cfg->p_callback(&a);
}
fsp_err_t R_SCI_SPI_Open(spi_ctrl_t *c, spi_cfg_t const *const cfg) {
  spi_instance_ctrl_t *x = c; if (!x || !cfg) return FSP_ERR_ASSERTION; if (x->open) return FSP_ERR_ALREADY_OPEN;
  if (cfg->operating_mode != SPI_MODE_MASTER) return FSP_ERR_UNSUPPORTED; if (cfg->channel != 0) return FSP_ERR_INVALID_CHANNEL;
  const spi_extended_cfg_t *e = cfg->p_extend; fr_core_init();
  fr_spi_cfg_t k = { .baud = e && e->p_baud_setting ? e->p_baud_setting->baud_bps : 1000000u, .cpol = cfg->clk_polarity == SPI_CLK_POLARITY_HIGH,
                     .cpha = cfg->clk_phase == SPI_CLK_PHASE_EDGE_EVEN, .lsb = cfg->bit_order == SPI_BIT_ORDER_LSB_FIRST, .bits = 8,
#ifdef FR_SPI_LOOPBACK
                     .loopback = 1,
#endif
  };
  fr_spi1_init(&k); x->open = 1; x->p_cfg = cfg; return FSP_SUCCESS;
}
/* RA completes a transfer from interrupts and then calls back; here the transfer runs to the end first and the callback runs on the same stack. */
fsp_err_t R_SCI_SPI_WriteRead(spi_ctrl_t *const c, void const *src, void *dst, uint32_t const n, spi_bit_width_t const w) {
  spi_instance_ctrl_t *x = c; if (!x || !n) return FSP_ERR_ASSERTION; if (!x->open) return FSP_ERR_NOT_OPEN;
  if (w != SPI_BIT_WIDTH_8_BITS) return FSP_ERR_UNSUPPORTED;
  for (uint32_t i = 0; i < n; i++) { uint32_t r = fr_spi1_xfer(src ? ((const uint8_t *)src)[i] : 0u); if (dst) ((uint8_t *)dst)[i] = (uint8_t)r; }
  while (DL_SPI_isBusy(SPI1)) { }
  spi_cb(x, SPI_EVENT_TRANSFER_COMPLETE); return FSP_SUCCESS;
}
fsp_err_t R_SCI_SPI_Write(spi_ctrl_t *const c, void const *s, uint32_t const n, spi_bit_width_t const w) { return R_SCI_SPI_WriteRead(c, s, 0, n, w); }
fsp_err_t R_SCI_SPI_Read(spi_ctrl_t *const c, void *d, uint32_t const n, spi_bit_width_t const w) { return R_SCI_SPI_WriteRead(c, 0, d, n, w); }
fsp_err_t R_SCI_SPI_Close(spi_ctrl_t *const c) { spi_instance_ctrl_t *x = c; if (!x->open) return FSP_ERR_NOT_OPEN; DL_SPI_disable(SPI1); x->open = 0; return FSP_SUCCESS; }
fsp_err_t R_SPI_Open(spi_ctrl_t *c, spi_cfg_t const *const p) { return R_SCI_SPI_Open(c, p); }
fsp_err_t R_SPI_Read(spi_ctrl_t *const c, void *d, uint32_t const n, spi_bit_width_t const w) { return R_SCI_SPI_Read(c, d, n, w); }
fsp_err_t R_SPI_Write(spi_ctrl_t *const c, void const *s, uint32_t const n, spi_bit_width_t const w) { return R_SCI_SPI_Write(c, s, n, w); }
fsp_err_t R_SPI_WriteRead(spi_ctrl_t *const c, void const *s, void *d, uint32_t const n, spi_bit_width_t const w) { return R_SCI_SPI_WriteRead(c, s, d, n, w); }
fsp_err_t R_SPI_Close(spi_ctrl_t *const c) { return R_SCI_SPI_Close(c); }
const spi_api_t g_spi_on_sci_spi = { R_SCI_SPI_Open, R_SCI_SPI_Read, R_SCI_SPI_Write, R_SCI_SPI_WriteRead, R_SCI_SPI_Close };
const spi_api_t g_spi_on_spi = { R_SPI_Open, R_SPI_Read, R_SPI_Write, R_SPI_WriteRead, R_SPI_Close };

/* ================= r_iic_master (I2C1) ================= */
static void iic_cb(iic_master_instance_ctrl_t *x, i2c_master_event_t ev) {
  if (!x->p_cfg->p_callback) return;
  i2c_master_callback_args_t a = { .event = ev, .p_context = x->p_cfg->p_context }; x->p_cfg->p_callback(&a);
}
fsp_err_t R_IIC_MASTER_Open(i2c_master_ctrl_t *const c, i2c_master_cfg_t const *const cfg) {
  iic_master_instance_ctrl_t *x = c; if (!x || !cfg) return FSP_ERR_ASSERTION; if (x->open) return FSP_ERR_ALREADY_OPEN; if (cfg->channel != 0) return FSP_ERR_INVALID_CHANNEL;
  fr_core_init(); fr_i2c1_init((uint32_t)cfg->rate); x->open = 1; x->p_cfg = cfg; x->slave = cfg->slave; return FSP_SUCCESS;
}
fsp_err_t R_IIC_MASTER_SlaveAddressSet(i2c_master_ctrl_t *const c, uint32_t const s, i2c_master_addr_mode_t const m) {
  iic_master_instance_ctrl_t *x = c; if (m != I2C_MASTER_ADDR_MODE_7BIT) return FSP_ERR_UNSUPPORTED; x->slave = s; return FSP_SUCCESS;
}
#define IIC_FAIL (DL_I2C_INTERRUPT_CONTROLLER_NACK | DL_I2C_INTERRUPT_CONTROLLER_ARBITRATION_LOST)
static void iic_idle(uint32_t ms) { uint32_t t = fr_ms(); while ((DL_I2C_getControllerStatus(I2C1) & DL_I2C_CONTROLLER_STATUS_BUSY_BUS) && fr_ms() - t < ms) { } }
/* RA starts the transfer and reports from interrupts; here it runs to the end first, then the callback fires (TX_COMPLETE, RX_COMPLETE, or ABORTED on a NACK). */
fsp_err_t R_IIC_MASTER_Write(i2c_master_ctrl_t *const c, uint8_t *const s, uint32_t const n, bool const restart) {
  iic_master_instance_ctrl_t *x = c; if (!x || !s) return FSP_ERR_ASSERTION; if (!x->open) return FSP_ERR_NOT_OPEN; if (n > 0xFFFFu) return FSP_ERR_INVALID_SIZE;
  uint32_t t0 = fr_ms(); uint16_t sent;
  iic_idle(50); DL_I2C_clearInterruptStatus(I2C1, 0xFFFFFFFFu); DL_I2C_flushControllerTXFIFO(I2C1);
  sent = DL_I2C_fillControllerTXFIFO(I2C1, s, (uint16_t)n);
  DL_I2C_startControllerTransferAdvanced(I2C1, x->slave, DL_I2C_CONTROLLER_DIRECTION_TX, (uint16_t)n, DL_I2C_CONTROLLER_START_ENABLE,
      restart ? DL_I2C_CONTROLLER_STOP_DISABLE : DL_I2C_CONTROLLER_STOP_ENABLE, DL_I2C_CONTROLLER_ACK_DISABLE);   /* ACK off: the bit stays set, and the next read would acknowledge its last byte (the target can then hold SDA low) */
  for (;;) {
    uint32_t r = DL_I2C_getRawInterruptStatus(I2C1, 0xFFFFFFFFu);
    if (r & IIC_FAIL) { DL_I2C_flushControllerTXFIFO(I2C1); iic_idle(20); iic_cb(x, I2C_MASTER_EVENT_ABORTED); return FSP_SUCCESS; }
    if (r & DL_I2C_INTERRUPT_CONTROLLER_TX_DONE) break;
    if (sent < n) sent += DL_I2C_fillControllerTXFIFO(I2C1, &s[sent], (uint16_t)(n - sent));
    if (fr_ms() - t0 > 200) { iic_cb(x, I2C_MASTER_EVENT_ABORTED); return FSP_SUCCESS; }
  }
  if (!restart) iic_idle(200);
  iic_cb(x, I2C_MASTER_EVENT_TX_COMPLETE); return FSP_SUCCESS;
}
fsp_err_t R_IIC_MASTER_Read(i2c_master_ctrl_t *const c, uint8_t *const d, uint32_t const n, bool const restart) {
  iic_master_instance_ctrl_t *x = c; if (!x || !d) return FSP_ERR_ASSERTION; if (!x->open) return FSP_ERR_NOT_OPEN; if (n > 0xFFFFu) return FSP_ERR_INVALID_SIZE;
  uint32_t t0 = fr_ms(), got = 0; (void)restart;
  DL_I2C_clearInterruptStatus(I2C1, 0xFFFFFFFFu);
  DL_I2C_startControllerTransfer(I2C1, x->slave, DL_I2C_CONTROLLER_DIRECTION_RX, (uint16_t)n);
  while (got < n) {
    if (DL_I2C_getRawInterruptStatus(I2C1, IIC_FAIL)) { iic_idle(20); iic_cb(x, I2C_MASTER_EVENT_ABORTED); return FSP_SUCCESS; }
    if (!DL_I2C_isControllerRXFIFOEmpty(I2C1)) d[got++] = DL_I2C_receiveControllerData(I2C1);
    else if (fr_ms() - t0 > 200) { iic_cb(x, I2C_MASTER_EVENT_ABORTED); return FSP_SUCCESS; }
  }
  iic_idle(200); iic_cb(x, I2C_MASTER_EVENT_RX_COMPLETE); return FSP_SUCCESS;
}
fsp_err_t R_IIC_MASTER_Abort(i2c_master_ctrl_t *const c) { (void)c; DL_I2C_flushControllerTXFIFO(I2C1); return FSP_SUCCESS; }
fsp_err_t R_IIC_MASTER_Close(i2c_master_ctrl_t *const c) { iic_master_instance_ctrl_t *x = c; if (!x->open) return FSP_ERR_NOT_OPEN; DL_I2C_disableController(I2C1); x->open = 0; return FSP_SUCCESS; }
const i2c_master_api_t g_i2c_master_on_iic = { R_IIC_MASTER_Open, R_IIC_MASTER_Read, R_IIC_MASTER_Write, R_IIC_MASTER_Abort, R_IIC_MASTER_SlaveAddressSet, R_IIC_MASTER_Close };

/* ================= r_gpt (PWM on TIMG7: GTIOCA is CC0 on PA26, GTIOCB is CC1 on PA27) ================= */
fsp_err_t R_GPT_Open(timer_ctrl_t *const c, timer_cfg_t const *const cfg) {
  gpt_instance_ctrl_t *x = c; if (!x || !cfg) return FSP_ERR_ASSERTION; if (x->open) return FSP_ERR_ALREADY_OPEN; if (cfg->channel != 0) return FSP_ERR_INVALID_CHANNEL;
  if (cfg->mode != TIMER_MODE_PWM) return FSP_ERR_UNSUPPORTED;
  fr_core_init();
  uint32_t div = 1u << (uint32_t)cfg->source_div; uint32_t d8 = 1u;
  while (div / d8 > 256u && d8 < 8u) d8++;
  uint32_t pre = div / d8; if (pre < 1u) pre = 1u; if (pre > 256u) pre = 256u;
  DL_TimerG_reset(TIMG7); DL_TimerG_enablePower(TIMG7); delay_cycles(16);
  DL_TimerG_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = (DL_TIMER_CLOCK_DIVIDE)(d8 - 1u), .prescale = (uint8_t)(pre - 1u) };
  DL_TimerG_setClockConfig(TIMG7, &cc);
  x->period = cfg->period_counts;
  DL_TimerG_PWMConfig pc = { .period = cfg->period_counts - 1u, .pwmMode = DL_TIMER_PWM_MODE_EDGE_ALIGN, .isTimerWithFourCC = false, .startTimer = DL_TIMER_STOP };
  DL_TimerG_initPWMMode(TIMG7, &pc);
  DL_TimerG_setCounterControl(TIMG7, DL_TIMER_CZC_CCCTL0_ZCOND, DL_TIMER_CAC_CCCTL0_ACOND, DL_TIMER_CLC_CCCTL0_LCOND);
  for (int ch = 0; ch < 2; ch++) {
    DL_TimerG_setCaptureCompareOutCtl(TIMG7, DL_TIMER_CC_OCTL_INIT_VAL_LOW, DL_TIMER_CC_OCTL_INV_OUT_DISABLED, DL_TIMER_CC_OCTL_SRC_FUNCVAL, ch);
    DL_TimerG_setCaptCompUpdateMethod(TIMG7, DL_TIMER_CC_UPDATE_METHOD_IMMEDIATE, ch);
  }
  x->open = 1; x->p_cfg = cfg;
  R_GPT_DutyCycleSet(c, cfg->duty_cycle_counts, GPT_IO_PIN_GTIOCA); R_GPT_DutyCycleSet(c, cfg->duty_cycle_counts, GPT_IO_PIN_GTIOCB);
  return FSP_SUCCESS;
}
fsp_err_t R_GPT_DutyCycleSet(timer_ctrl_t *const c, uint32_t const duty, uint32_t const pin) {
  gpt_instance_ctrl_t *x = c; if (!x->open) return FSP_ERR_NOT_OPEN; if (duty > x->period) return FSP_ERR_INVALID_ARGUMENT;
  uint32_t cc = duty >= x->period ? 0u : x->period - duty;          /* the counter runs down and the pin is high while it is above the compare value */
  if (pin == GPT_IO_PIN_GTIOCB) DL_TimerG_setCaptureCompareValue(TIMG7, cc, DL_TIMER_CC_1_INDEX); else DL_TimerG_setCaptureCompareValue(TIMG7, cc, DL_TIMER_CC_0_INDEX);
  return FSP_SUCCESS;
}
fsp_err_t R_GPT_PeriodSet(timer_ctrl_t *const c, uint32_t const p) { gpt_instance_ctrl_t *x = c; x->period = p; DL_TimerG_setLoadValue(TIMG7, p - 1u); return FSP_SUCCESS; }
fsp_err_t R_GPT_Start(timer_ctrl_t *const c) {
  gpt_instance_ctrl_t *x = c; if (!x->open) return FSP_ERR_NOT_OPEN;
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM59, IOMUX_PINCM59_PF_TIMG7_CCP0); DL_GPIO_enableOutput(GPIOA, 1u << 26);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM60, IOMUX_PINCM60_PF_TIMG7_CCP1); DL_GPIO_enableOutput(GPIOA, 1u << 27);
  DL_TimerG_setCCPDirection(TIMG7, DL_TIMER_CC0_OUTPUT | DL_TIMER_CC1_OUTPUT);
  DL_TimerG_enableClock(TIMG7); DL_TimerG_startCounter(TIMG7); return FSP_SUCCESS;
}
fsp_err_t R_GPT_Stop(timer_ctrl_t *const c) { (void)c; DL_TimerG_stopCounter(TIMG7); return FSP_SUCCESS; }
fsp_err_t R_GPT_Close(timer_ctrl_t *const c) { gpt_instance_ctrl_t *x = c; DL_TimerG_stopCounter(TIMG7); x->open = 0; return FSP_SUCCESS; }

/* NXP MCUXpresso SDK driver API on MSPM0 DriverLib: implementation for the LP-MSPM0G3507. See fr_mcux_mspm0.h. */
#include "fr_mcux_mspm0.h"

void SDK_DelayAtLeastUs(uint32_t us, uint32_t clk) { (void)clk; fr_delay_us(us); }

/* ================= GPIO ================= */
void GPIO_PinInit(GPIO_Type *base, uint32_t pin, const gpio_pin_config_t *c) {
  if (c->pinDirection == kGPIO_DigitalOutput) fr_gpio_out(base, (int)pin, c->outputLogic);
  else fr_gpio_in(base, (int)pin, 0);                    /* the pull comes from the board's pin set-up, as on NXP's PORT or IOCON */
}
void GPIO_SetPinInterruptConfig(GPIO_Type *base, uint32_t pin, gpio_interrupt_config_t cfg) {
  int edge = cfg == kGPIO_InterruptRisingEdge ? 1 : cfg == kGPIO_InterruptFallingEdge ? 2 : cfg == kGPIO_InterruptEitherEdge ? 3 : 0;
  if (edge) fr_gpio_edge(base, (int)pin, edge); else DL_GPIO_disableInterrupt(base, 1u << pin);   /* level triggers: no MSPM0 equivalent */
}
uint32_t GPIO_GpioGetInterruptFlags(GPIO_Type *base) { return DL_GPIO_getEnabledInterruptStatus(base, 0xFFFFFFFFu); }
void GPIO_GpioClearInterruptFlags(GPIO_Type *base, uint32_t mask) { DL_GPIO_clearInterruptStatus(base, mask); }

/* ================= LPUART ================= */
static lpuart_handle_t *g_uh;
void LPUART_GetDefaultConfig(lpuart_config_t *c) {
  memset(c, 0, sizeof *c);
  c->baudRate_Bps = 115200u; c->parityMode = kLPUART_ParityDisabled; c->dataBitsCount = kLPUART_EightDataBits; c->stopBitCount = kLPUART_OneStopBit;
}
status_t LPUART_Init(LPUART_Type *base, const lpuart_config_t *c, uint32_t clk) {
  (void)clk; if (base != UART0) return kStatus_InvalidArgument;            /* only UART0's pins are routed */
  fr_uart_cfg_t k = { .baud = c->baudRate_Bps, .parity = c->parityMode == kLPUART_ParityEven ? 1 : c->parityMode == kLPUART_ParityOdd ? 2 : 0,
                      .two_stop = c->stopBitCount == kLPUART_TwoStopBit, .bits7 = c->dataBitsCount == kLPUART_SevenDataBits,
#ifdef FR_UART_LOOPBACK
                      .loopback = 1,
#endif
  };
  fr_uart0_init(&k);
  return kStatus_Success;
}
void LPUART_Deinit(LPUART_Type *base) { DL_UART_Main_disable(base); DL_UART_Main_disablePower(base); }
status_t LPUART_WriteBlocking(LPUART_Type *base, const uint8_t *d, size_t n) {
  (void)base; for (size_t i = 0; i < n; i++) fr_uart0_put(d[i]);
  fr_uart0_flush(); return kStatus_Success;                                /* NXP returns after the last byte is shifted out */
}
status_t LPUART_ReadBlocking(LPUART_Type *base, uint8_t *d, size_t n) {
  (void)base; for (size_t i = 0; i < n; i++) { while (!fr_uart0_get(&d[i])) { } } return kStatus_Success;
}
uint32_t LPUART_GetStatusFlags(LPUART_Type *u) {
  uint32_t f = 0;
  if (!DL_UART_Main_isTXFIFOFull(u)) f |= kLPUART_TxDataRegEmptyFlag;
  if (!DL_UART_Main_isBusy(u)) f |= kLPUART_TransmissionCompleteFlag;
  if (!DL_UART_Main_isRXFIFOEmpty(u)) f |= kLPUART_RxDataRegFullFlag;
  if (DL_UART_Main_isTXFIFOEmpty(u)) f |= kLPUART_TxFifoEmptyFlag;
  if (DL_UART_Main_isRXFIFOEmpty(u)) f |= kLPUART_RxFifoEmptyFlag;
  uint32_t r = DL_UART_Main_getRawInterruptStatus(u, DL_UART_MAIN_INTERRUPT_OVERRUN_ERROR | DL_UART_MAIN_INTERRUPT_FRAMING_ERROR | DL_UART_MAIN_INTERRUPT_PARITY_ERROR | DL_UART_MAIN_INTERRUPT_NOISE_ERROR);
  if (r & DL_UART_MAIN_INTERRUPT_OVERRUN_ERROR) f |= kLPUART_RxOverrunFlag;
  if (r & DL_UART_MAIN_INTERRUPT_FRAMING_ERROR) f |= kLPUART_FramingErrorFlag;
  if (r & DL_UART_MAIN_INTERRUPT_PARITY_ERROR) f |= kLPUART_ParityErrorFlag;
  if (r & DL_UART_MAIN_INTERRUPT_NOISE_ERROR) f |= kLPUART_NoiseErrorFlag;
  return f;
}
status_t LPUART_ClearStatusFlags(LPUART_Type *u, uint32_t m) {
  uint32_t c = 0;
  if (m & kLPUART_RxOverrunFlag) c |= DL_UART_MAIN_INTERRUPT_OVERRUN_ERROR;
  if (m & kLPUART_FramingErrorFlag) c |= DL_UART_MAIN_INTERRUPT_FRAMING_ERROR;
  if (m & kLPUART_ParityErrorFlag) c |= DL_UART_MAIN_INTERRUPT_PARITY_ERROR;
  if (m & kLPUART_NoiseErrorFlag) c |= DL_UART_MAIN_INTERRUPT_NOISE_ERROR;
  DL_UART_Main_clearInterruptStatus(u, c); return kStatus_Success;
}
static uint32_t irq_mask(uint32_t m) {
  uint32_t d = 0;
  if (m & kLPUART_TxDataRegEmptyInterruptEnable) d |= DL_UART_MAIN_INTERRUPT_TX;
  if (m & kLPUART_TransmissionCompleteInterruptEnable) d |= DL_UART_MAIN_INTERRUPT_EOT_DONE;
  if (m & kLPUART_RxDataRegFullInterruptEnable) d |= DL_UART_MAIN_INTERRUPT_RX;
  if (m & kLPUART_RxOverrunInterruptEnable) d |= DL_UART_MAIN_INTERRUPT_OVERRUN_ERROR;
  if (m & kLPUART_FramingErrorInterruptEnable) d |= DL_UART_MAIN_INTERRUPT_FRAMING_ERROR;
  if (m & kLPUART_ParityErrorInterruptEnable) d |= DL_UART_MAIN_INTERRUPT_PARITY_ERROR;
  if (m & kLPUART_NoiseErrorInterruptEnable) d |= DL_UART_MAIN_INTERRUPT_NOISE_ERROR;
  return d;
}
void LPUART_EnableInterrupts(LPUART_Type *u, uint32_t m) { DL_UART_Main_enableInterrupt(u, irq_mask(m)); }
void LPUART_DisableInterrupts(LPUART_Type *u, uint32_t m) { DL_UART_Main_disableInterrupt(u, irq_mask(m)); }

void LPUART_TransferCreateHandle(LPUART_Type *base, lpuart_handle_t *h, lpuart_transfer_callback_t cb, void *ud) {
  (void)base; memset(h, 0, sizeof *h); h->callback = cb; h->userData = ud; g_uh = h;
  NVIC_EnableIRQ(UART0_INT_IRQn);
}
void LPUART_TransferStartRingBuffer(LPUART_Type *u, lpuart_handle_t *h, uint8_t *rb, size_t n) {
  h->rxRingBuffer = rb; h->rxRingBufferSize = n; h->rxRingBufferHead = h->rxRingBufferTail = 0;
  DL_UART_Main_enableInterrupt(u, DL_UART_MAIN_INTERRUPT_RX);
}
status_t LPUART_TransferSendNonBlocking(LPUART_Type *u, lpuart_handle_t *h, lpuart_transfer_t *x) {
  if (h->txState) return kStatus_LPUART_TxBusy;
  h->txData = x->txData; h->txDataSize = h->txDataSizeAll = x->dataSize; h->txState = 1;
  /* the TX interrupt follows the FIFO draining below its level, so fill the FIFO first */
  while (h->txDataSize && !DL_UART_Main_isTXFIFOFull(u)) { DL_UART_Main_transmitData(u, *h->txData++); h->txDataSize--; }
  DL_UART_Main_enableInterrupt(u, h->txDataSize ? DL_UART_MAIN_INTERRUPT_TX : DL_UART_MAIN_INTERRUPT_EOT_DONE); return kStatus_Success;
}
status_t LPUART_TransferReceiveNonBlocking(LPUART_Type *u, lpuart_handle_t *h, lpuart_transfer_t *x, size_t *got) {
  size_t n = 0;
  if (h->rxState) return kStatus_LPUART_RxBusy;
  while (n < x->dataSize && h->rxRingBuffer && h->rxRingBufferHead != h->rxRingBufferTail) {   /* NXP serves the request from the ring buffer first */
    x->data[n++] = h->rxRingBuffer[h->rxRingBufferTail];
    h->rxRingBufferTail = (uint16_t)((h->rxRingBufferTail + 1u) % h->rxRingBufferSize);
  }
  if (got) *got = n;
  if (n == x->dataSize) return kStatus_Success;
  h->rxData = x->data + n; h->rxDataSize = h->rxDataSizeAll = x->dataSize - n; h->rxState = 1;
  DL_UART_Main_enableInterrupt(u, DL_UART_MAIN_INTERRUPT_RX); return kStatus_Success;
}
void LPUART_TransferAbortSend(LPUART_Type *u, lpuart_handle_t *h) { DL_UART_Main_disableInterrupt(u, DL_UART_MAIN_INTERRUPT_TX); h->txDataSize = 0; h->txState = 0; }
void LPUART_TransferAbortReceive(LPUART_Type *u, lpuart_handle_t *h) { (void)u; h->rxDataSize = 0; h->rxState = 0; }
void LPUART_TransferHandleIRQ(LPUART_Type *u, void *ih) {
  lpuart_handle_t *h = (lpuart_handle_t *)ih;
  switch (DL_UART_Main_getPendingInterrupt(u)) {
    case DL_UART_MAIN_IIDX_TX:
      while (h->txDataSize && !DL_UART_Main_isTXFIFOFull(u)) { DL_UART_Main_transmitData(u, *h->txData++); h->txDataSize--; }
      if (!h->txDataSize) { DL_UART_Main_disableInterrupt(u, DL_UART_MAIN_INTERRUPT_TX); DL_UART_Main_enableInterrupt(u, DL_UART_MAIN_INTERRUPT_EOT_DONE); }
      break;
    case DL_UART_MAIN_IIDX_EOT_DONE:
      DL_UART_Main_disableInterrupt(u, DL_UART_MAIN_INTERRUPT_EOT_DONE); h->txState = 0;
      if (h->callback) h->callback(u, h, kStatus_LPUART_TxIdle, h->userData);
      break;
    case DL_UART_MAIN_IIDX_RX:
      while (!DL_UART_Main_isRXFIFOEmpty(u)) {
        uint8_t b = DL_UART_Main_receiveData(u);
        if (h->rxState && h->rxDataSize) { *h->rxData++ = b; h->rxDataSize--; }
        else if (h->rxRingBuffer) { uint16_t nx = (uint16_t)((h->rxRingBufferHead + 1u) % h->rxRingBufferSize); if (nx != h->rxRingBufferTail) { h->rxRingBuffer[h->rxRingBufferHead] = b; h->rxRingBufferHead = nx; } }
      }
      if (h->rxState && !h->rxDataSize) {
        h->rxState = 0; if (!h->rxRingBuffer) DL_UART_Main_disableInterrupt(u, DL_UART_MAIN_INTERRUPT_RX);
        if (h->callback) h->callback(u, h, kStatus_LPUART_RxIdle, h->userData);
      }
      break;
    default: break;
  }
}
/* NXP's vector table calls the driver; here the vector is weak so an application handler (lpuart_interrupt) replaces it */
__attribute__((weak)) void UART0_IRQHandler(void) { if (g_uh) LPUART_TransferHandleIRQ(UART0, g_uh); else DL_UART_Main_clearInterruptStatus(UART0, 0xFFFFFFFFu); }

/* ================= LPSPI ================= */
void LPSPI_MasterGetDefaultConfig(lpspi_master_config_t *c) {
  memset(c, 0, sizeof *c);
  c->baudRate = 500000u; c->bitsPerFrame = 8u; c->cpol = kLPSPI_ClockPolarityActiveHigh; c->cpha = kLPSPI_ClockPhaseFirstEdge; c->direction = kLPSPI_MsbFirst;
  c->whichPcs = kLPSPI_Pcs0; c->pcsActiveHighOrLow = kLPSPI_PcsActiveLow; c->pinCfg = kLPSPI_SdiInSdoOut; c->dataOutConfig = kLpspiDataOutRetained;
}
void LPSPI_MasterInit(LPSPI_Type *base, const lpspi_master_config_t *c, uint32_t clk) {
  (void)clk; if (base != SPI1) return;
  fr_spi_cfg_t k = { .baud = c->baudRate, .cpol = c->cpol, .cpha = c->cpha, .lsb = c->direction == kLPSPI_LsbFirst, .bits = (uint8_t)c->bitsPerFrame,
#ifdef FR_SPI_LOOPBACK
                     .loopback = 1,
#endif
  };
  fr_spi1_init(&k);
}
void LPSPI_Deinit(LPSPI_Type *base) { DL_SPI_disable(base); DL_SPI_disablePower(base); }
status_t LPSPI_MasterTransferBlocking(LPSPI_Type *base, lpspi_transfer_t *t) {
  if (base != SPI1 || (!t->txData && !t->rxData) || !t->dataSize) return kStatus_InvalidArgument;
  for (size_t i = 0; i < t->dataSize; i++) { uint32_t r = fr_spi1_xfer(t->txData ? t->txData[i] : 0u); if (t->rxData) t->rxData[i] = (uint8_t)r; }
  while (DL_SPI_isBusy(base)) { }
  return kStatus_Success;
}

/* ================= LPI2C (controller) ================= */
static uint8_t g_i2c_addr; static lpi2c_direction_t g_i2c_dir;
void LPI2C_MasterGetDefaultConfig(lpi2c_master_config_t *c) { memset(c, 0, sizeof *c); c->enableMaster = true; c->baudRate_Hz = 100000u; }
void LPI2C_MasterInit(LPI2C_Type *base, const lpi2c_master_config_t *c, uint32_t clk) { (void)clk; if (base == I2C1) fr_i2c1_init(c->baudRate_Hz); }
void LPI2C_MasterDeinit(LPI2C_Type *base) { DL_I2C_disableController(base); DL_I2C_disablePower(base); }
uint32_t LPI2C_MasterGetStatusFlags(LPI2C_Type *i) {
  uint32_t f = 0, s = DL_I2C_getControllerStatus(i);
  if (s & DL_I2C_CONTROLLER_STATUS_BUSY_BUS) f |= kLPI2C_MasterBusBusyFlag;
  if (s & DL_I2C_CONTROLLER_STATUS_BUSY) f |= kLPI2C_MasterBusyFlag;
  if (s & DL_I2C_CONTROLLER_STATUS_ERROR) f |= kLPI2C_MasterNackDetectFlag;
  if (s & DL_I2C_CONTROLLER_STATUS_ARBITRATION_LOST) f |= kLPI2C_MasterArbitrationLostFlag;
  return f;
}
#define I2C_FAIL (DL_I2C_INTERRUPT_CONTROLLER_NACK | DL_I2C_INTERRUPT_CONTROLLER_ARBITRATION_LOST)
static status_t i2c_wait_idle(I2C_Regs *i, uint32_t t0, uint32_t ms) {
  while (DL_I2C_getControllerStatus(i) & DL_I2C_CONTROLLER_STATUS_BUSY_BUS) if (fr_ms() - t0 > ms) return kStatus_LPI2C_Timeout;
  return kStatus_Success;
}
static status_t i2c_write(I2C_Regs *i, uint8_t a7, const uint8_t *d, size_t n, int stop, uint32_t t0) {
  uint16_t sent;
  if (i2c_wait_idle(i, t0, 50)) return kStatus_LPI2C_Busy;
  DL_I2C_clearInterruptStatus(i, 0xFFFFFFFFu); DL_I2C_flushControllerTXFIFO(i);
  sent = DL_I2C_fillControllerTXFIFO(i, (uint8_t *)d, (uint16_t)n);
  DL_I2C_startControllerTransferAdvanced(i, a7, DL_I2C_CONTROLLER_DIRECTION_TX, (uint16_t)n, DL_I2C_CONTROLLER_START_ENABLE,
      stop ? DL_I2C_CONTROLLER_STOP_ENABLE : DL_I2C_CONTROLLER_STOP_DISABLE, DL_I2C_CONTROLLER_ACK_DISABLE);   /* ACK off: the bit stays set, and the next read would acknowledge its last byte (the target can then hold SDA low) */
  for (;;) {
    uint32_t r = DL_I2C_getRawInterruptStatus(i, 0xFFFFFFFFu);
    if (r & I2C_FAIL) { DL_I2C_flushControllerTXFIFO(i); if (stop) i2c_wait_idle(i, fr_ms(), 20); return (r & DL_I2C_INTERRUPT_CONTROLLER_NACK) ? kStatus_LPI2C_Nak : kStatus_LPI2C_ArbitrationLost; }
    if (r & DL_I2C_INTERRUPT_CONTROLLER_TX_DONE) break;
    if (sent < n) sent += DL_I2C_fillControllerTXFIFO(i, (uint8_t *)&d[sent], (uint16_t)(n - sent));
    if (fr_ms() - t0 > 200) return kStatus_LPI2C_Timeout;
  }
  return stop ? i2c_wait_idle(i, t0, 200) : kStatus_Success;
}
static status_t i2c_read(I2C_Regs *i, uint8_t a7, uint8_t *d, size_t n, uint32_t t0) {
  size_t got = 0;
  DL_I2C_clearInterruptStatus(i, 0xFFFFFFFFu);
  DL_I2C_startControllerTransfer(i, a7, DL_I2C_CONTROLLER_DIRECTION_RX, (uint16_t)n);
  while (got < n) {
    if (DL_I2C_getRawInterruptStatus(i, I2C_FAIL)) { i2c_wait_idle(i, fr_ms(), 20); return kStatus_LPI2C_Nak; }
    if (!DL_I2C_isControllerRXFIFOEmpty(i)) d[got++] = DL_I2C_receiveControllerData(i);
    else if (fr_ms() - t0 > 200) return kStatus_LPI2C_Timeout;
  }
  return i2c_wait_idle(i, t0, 200);
}
/* NXP's Start, Send, Stop and Receive are separate bus steps; MSPM0 needs the byte count with the start. Start remembers the address,
   Send and Receive run the whole transfer with STOP at the end, and Stop only waits for the bus to go idle. */
status_t LPI2C_MasterStart(LPI2C_Type *base, uint8_t address, lpi2c_direction_t dir) {
  (void)base; g_i2c_addr = address; g_i2c_dir = dir; return kStatus_Success;
}
status_t LPI2C_MasterSend(LPI2C_Type *base, void *tx, size_t n) { return i2c_write(base, g_i2c_addr, tx, n, 1, fr_ms()); }
status_t LPI2C_MasterReceive(LPI2C_Type *base, void *rx, size_t n) { return i2c_read(base, g_i2c_addr, rx, n, fr_ms()); }
status_t LPI2C_MasterStop(LPI2C_Type *base) { return i2c_wait_idle(base, fr_ms(), 50); }
status_t LPI2C_MasterTransferBlocking(LPI2C_Type *base, lpi2c_master_transfer_t *t) {
  uint32_t t0 = fr_ms(); uint8_t a = (uint8_t)t->slaveAddress; status_t s;
  if (t->subaddressSize) {
    uint8_t sub[4]; size_t k = t->subaddressSize > 4 ? 4 : t->subaddressSize;
    for (size_t j = 0; j < k; j++) sub[j] = (uint8_t)(t->subaddress >> (8 * (k - 1 - j)));   /* NXP sends the most significant byte first */
    if (t->direction == kLPI2C_Write) {
      uint8_t buf[4 + 128]; if (t->dataSize > 128) return kStatus_InvalidArgument;
      memcpy(buf, sub, k); if (t->dataSize) memcpy(buf + k, t->data, t->dataSize);
      return i2c_write(base, a, buf, k + t->dataSize, !(t->flags & kLPI2C_TransferNoStopFlag), t0);
    }
    if ((s = i2c_write(base, a, sub, k, 0, t0)) != kStatus_Success) return s;   /* no STOP: the read starts with a repeated start */
  } else if (t->direction == kLPI2C_Write) {
    if (!t->dataSize) { uint8_t z = 0; return i2c_write(base, a, &z, 0, 1, t0); }
    return i2c_write(base, a, t->data, t->dataSize, !(t->flags & kLPI2C_TransferNoStopFlag), t0);
  }
  return i2c_read(base, a, t->data, t->dataSize, t0);
}
void LPI2C_MasterTransferCreateHandle(LPI2C_Type *base, lpi2c_master_handle_t *h, lpi2c_master_transfer_callback_t cb, void *ud) {
  (void)base; memset(h, 0, sizeof *h); h->completionCallback = cb; h->userData = ud;
}
/* NXP's non-blocking call returns at once and the callback fires from the interrupt; here the transfer runs to the end first, then the callback runs on the same stack */
status_t LPI2C_MasterTransferNonBlocking(LPI2C_Type *base, lpi2c_master_handle_t *h, lpi2c_master_transfer_t *t) {
  status_t s = LPI2C_MasterTransferBlocking(base, t);
  h->transfer = *t; h->transferCount = s == kStatus_Success ? t->dataSize : 0;
  if (h->completionCallback) h->completionCallback(base, h, s, h->userData);
  return kStatus_Success;
}

/* ================= fsl_debug_console ================= */
status_t DbgConsole_Init(uint32_t instance, uint32_t baud, uint8_t device, uint32_t clk) {
  (void)instance; (void)device; (void)clk;
  lpuart_config_t c; LPUART_GetDefaultConfig(&c); c.baudRate_Bps = baud; c.enableTx = c.enableRx = true;
  return LPUART_Init(UART0, &c, 0);
}
int DbgConsole_Putchar(int ch) { fr_uart0_put((uint8_t)ch); return ch; }
int DbgConsole_Getchar(void) { uint8_t b; while (!fr_uart0_get(&b)) { } return b; }
int DbgConsole_Printf(const char *fmt, ...) {
  char buf[160]; va_list ap; va_start(ap, fmt); int n = vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
  for (int i = 0; i < n && i < (int)sizeof buf - 1; i++) fr_uart0_put((uint8_t)buf[i]);
  return n;
}

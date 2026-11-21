/* STM32 HAL on MSPM0 DriverLib: implementation for the LP-MSPM0G3507. See stm32_hal_mspm0.h. */
#include "stm32_hal_mspm0.h"
#include "fr_pincm_g3507.h"

static volatile uint32_t uwTick;
void HAL_IncTick(void) { uwTick++; }
uint32_t HAL_GetTick(void) { return uwTick; }
__attribute__((weak)) void SysTick_Handler(void) { uwTick++; }
void HAL_Delay(uint32_t ms) { uint32_t t0 = uwTick; while ((uint32_t)(uwTick - t0) < ms + 1u) { } }
void HAL_NVIC_SetPriority(IRQn_Type irq, uint32_t p, uint32_t s) { (void)s; NVIC_SetPriority(irq, p > 3 ? 3 : p); }
__attribute__((weak)) void Error_Handler(void) { __disable_irq(); for (;;) { } }

static uint32_t timed_out(uint32_t t0, uint32_t timeout) {
  return timeout != HAL_MAX_DELAY && ((uint32_t)(uwTick - t0) > timeout);
}

HAL_StatusTypeDef HAL_Init(void) {
  DL_GPIO_reset(GPIOA); DL_GPIO_reset(GPIOB);
  DL_GPIO_enablePower(GPIOA); DL_GPIO_enablePower(GPIOB);
  delay_cycles(16);
  SysTick_Config(FR_CPUCLK_HZ / 1000u);
  return HAL_OK;
}

/* ================= GPIO and EXTI ================= */
static int pincm_of(GPIO_TypeDef *port, int pin) { return (port == GPIOA ? FR_PINCM_A[pin] : FR_PINCM_B[pin]) - 1; }

void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *in) {
  for (int pin = 0; pin < 32; pin++) {
    uint32_t m = 1u << pin;
    if (!(in->Pin & m)) continue;
    int pc = pincm_of(port, pin);
    if (pc < 0) continue;                                    /* pin not on this package */
    uint32_t res = in->Pull == GPIO_PULLUP ? DL_GPIO_RESISTOR_PULL_UP
                 : in->Pull == GPIO_PULLDOWN ? DL_GPIO_RESISTOR_PULL_DOWN : DL_GPIO_RESISTOR_NONE;
    switch (in->Mode & 0xFFu) {
      case GPIO_MODE_OUTPUT_PP:
      case GPIO_MODE_OUTPUT_OD:
        DL_GPIO_initDigitalOutputFeatures(pc, DL_GPIO_INVERSION_DISABLE, res, DL_GPIO_DRIVE_STRENGTH_LOW, DL_GPIO_HIZ_DISABLE);
        if ((in->Mode & 0xFFu) == GPIO_MODE_OUTPUT_OD) DL_GPIO_enableHiZ(pc);
        DL_GPIO_enableOutput(port, m);
        /* input buffer stays on so the pin can be read back, as on ST's GPIO_ODR/IDR pair */
        IOMUX->SECCFG.PINCM[pc] |= IOMUX_PINCM_INENA_ENABLE;
        break;
      case GPIO_MODE_ANALOG:
        DL_GPIO_initPeripheralAnalogFunction(pc);
        break;
      default:                                               /* input and the three IT modes */
        DL_GPIO_initDigitalInputFeatures(pc, DL_GPIO_INVERSION_DISABLE, res, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
        break;
    }
    if (in->Mode & 0x10000000u) {                            /* EXTI: edge select, then arm */
      uint32_t edge = (in->Mode >> 20) & 3u;                 /* 1 rising, 2 falling, 3 both */
      volatile uint32_t *pol = pin < 16 ? &port->POLARITY15_0 : &port->POLARITY31_16;
      int sh = (pin & 15) * 2;
      *pol = (*pol & ~(3u << sh)) | (edge << sh);
      DL_GPIO_clearInterruptStatus(port, m);
      DL_GPIO_enableInterrupt(port, m);
    }
  }
}
void HAL_GPIO_DeInit(GPIO_TypeDef *port, uint32_t pin) {
  DL_GPIO_disableInterrupt(port, pin); DL_GPIO_disableOutput(port, pin);
  for (int i = 0; i < 32; i++) if ((pin >> i) & 1u) { int pc = pincm_of(port, i); if (pc >= 0) IOMUX->SECCFG.PINCM[pc] = 0; }
}
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint32_t pin, GPIO_PinState s) {
  if (s) DL_GPIO_setPins(p, pin); else DL_GPIO_clearPins(p, pin);
}
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint32_t pin) { return DL_GPIO_readPins(p, pin) ? GPIO_PIN_SET : GPIO_PIN_RESET; }
void HAL_GPIO_TogglePin(GPIO_TypeDef *p, uint32_t pin) { DL_GPIO_togglePins(p, pin); }

__weak void HAL_GPIO_EXTI_Callback(uint16_t pin) { (void)pin; }
__weak void HAL_GPIO_EXTI_Rising_Callback(uint16_t pin) { (void)pin; }
__weak void HAL_GPIO_EXTI_Falling_Callback(uint16_t pin) { (void)pin; }
void HAL_GPIO_EXTI_IRQHandler(uint16_t pin) { (void)pin; }   /* ST's _it.c calls this; the shim's own vector does the work */

static void gpio_irq(GPIO_TypeDef *port) {
  uint32_t st = DL_GPIO_getEnabledInterruptStatus(port, 0xFFFFFFFFu);
  DL_GPIO_clearInterruptStatus(port, st);
  for (int i = 0; i < 32; i++) if ((st >> i) & 1u) {
    uint16_t pin = (uint16_t)(1u << i);        /* pins 16 to 31 do not fit ST's uint16_t: not reported */
    if (i > 15) continue;
    if (DL_GPIO_readPins(port, pin)) HAL_GPIO_EXTI_Rising_Callback(pin); else HAL_GPIO_EXTI_Falling_Callback(pin);
    HAL_GPIO_EXTI_Callback(pin);
  }
}

/* ================= UART ================= */
static UART_HandleTypeDef *g_uart[4];
static int uart_idx(UART_Regs *u) { return u == UART0 ? 0 : u == UART1 ? 1 : u == UART2 ? 2 : 3; }

HAL_StatusTypeDef HAL_UART_Init(UART_HandleTypeDef *h) {
  UART_Regs *u = h->Instance;
  if (u != UART0) return HAL_ERROR;                        /* only UART0's pins are routed in this shim */
  DL_UART_Main_reset(u); DL_UART_Main_enablePower(u); delay_cycles(16);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM21, IOMUX_PINCM21_PF_UART0_TX);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM22, IOMUX_PINCM22_PF_UART0_RX);
  static const DL_UART_Main_ClockConfig cc = { .clockSel = DL_UART_MAIN_CLOCK_BUSCLK, .divideRatio = DL_UART_MAIN_CLOCK_DIVIDE_RATIO_1 };
  DL_UART_Main_setClockConfig(u, &cc);
  DL_UART_Main_Config c = { .mode = DL_UART_MAIN_MODE_NORMAL, .direction = DL_UART_MAIN_DIRECTION_TX_RX, .flowControl = DL_UART_MAIN_FLOW_CONTROL_NONE,
    .parity = h->Init.Parity == UART_PARITY_EVEN ? DL_UART_MAIN_PARITY_EVEN : h->Init.Parity == UART_PARITY_ODD ? DL_UART_MAIN_PARITY_ODD : DL_UART_MAIN_PARITY_NONE,
    .wordLength = h->Init.WordLength == UART_WORDLENGTH_7B ? DL_UART_MAIN_WORD_LENGTH_7_BITS : DL_UART_MAIN_WORD_LENGTH_8_BITS,
    .stopBits = h->Init.StopBits == UART_STOPBITS_2 ? DL_UART_MAIN_STOP_BITS_TWO : DL_UART_MAIN_STOP_BITS_ONE };
  DL_UART_Main_init(u, &c);
  DL_UART_Main_setOversampling(u, DL_UART_OVERSAMPLING_RATE_16X);
  uint32_t baud = h->Init.BaudRate ? h->Init.BaudRate : 115200u;
  uint32_t x = (FR_CPUCLK_HZ * 4u + baud / 2u) / baud;     /* divisor in 1/64 units: clk / (16 * baud) * 64 */
  DL_UART_Main_setBaudRateDivisor(u, x >> 6, x & 63u);
  DL_UART_Main_enableFIFOs(u);
  DL_UART_Main_setRXFIFOThreshold(u, DL_UART_MAIN_RX_FIFO_LEVEL_ONE_ENTRY);
  DL_UART_Main_setTXFIFOThreshold(u, DL_UART_MAIN_TX_FIFO_LEVEL_EMPTY);
  DL_UART_Main_enable(u);
  h->gState = h->RxState = HAL_UART_STATE_READY; h->ErrorCode = 0;
  g_uart[uart_idx(u)] = h;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n, uint32_t to) {
  uint32_t t0 = uwTick;
  for (uint16_t i = 0; i < n; i++) {
    while (DL_UART_Main_isTXFIFOFull(h->Instance)) if (timed_out(t0, to)) return HAL_TIMEOUT;
    DL_UART_Main_transmitData(h->Instance, d[i]);
  }
  while (DL_UART_Main_isBusy(h->Instance)) if (timed_out(t0, to)) return HAL_TIMEOUT;   /* ST waits for TC */
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive(UART_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) {
  uint32_t t0 = uwTick;
  for (uint16_t i = 0; i < n; i++) {
    while (DL_UART_Main_isRXFIFOEmpty(h->Instance)) if (timed_out(t0, to)) return HAL_TIMEOUT;
    d[i] = DL_UART_Main_receiveData(h->Instance);
  }
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n) {
  if (h->gState != HAL_UART_STATE_READY) return HAL_BUSY;
  h->gState = HAL_UART_STATE_BUSY_TX; h->pTxBuffPtr = d; h->TxXferSize = n; h->TxXferCount = n;
  NVIC_EnableIRQ(UART0_INT_IRQn);
  DL_UART_Main_enableInterrupt(h->Instance, DL_UART_MAIN_INTERRUPT_TX);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *h, uint8_t *d, uint16_t n) {
  if (h->RxState != HAL_UART_STATE_READY) return HAL_BUSY;
  h->RxState = HAL_UART_STATE_BUSY_RX; h->pRxBuffPtr = d; h->RxXferSize = n; h->RxXferCount = n;
  NVIC_EnableIRQ(UART0_INT_IRQn);
  DL_UART_Main_enableInterrupt(h->Instance, DL_UART_MAIN_INTERRUPT_RX);
  return HAL_OK;
}
/* DMA: channel 0 moves UART TX, channel 1 moves UART RX; both single transfers of n bytes, no circular mode */
static void dma_start_x(uint8_t ch, uint32_t trig, uint32_t src, uint32_t dst, int src_inc, uint16_t n, int irq) {
  DL_DMA_Config c = { .trigger = (uint8_t)trig, .triggerType = DL_DMA_TRIGGER_TYPE_EXTERNAL, .transferMode = DL_DMA_SINGLE_TRANSFER_MODE,
    .extendedMode = DL_DMA_NORMAL_MODE, .srcWidth = DL_DMA_WIDTH_BYTE, .destWidth = DL_DMA_WIDTH_BYTE,
    .srcIncrement = src_inc ? DL_DMA_ADDR_INCREMENT : DL_DMA_ADDR_UNCHANGED, .destIncrement = src_inc ? DL_DMA_ADDR_UNCHANGED : DL_DMA_ADDR_INCREMENT };
  DL_DMA_initChannel(DMA, ch, &c);
  DL_DMA_setSrcAddr(DMA, ch, src); DL_DMA_setDestAddr(DMA, ch, dst);
  DL_DMA_setTransferSize(DMA, ch, n);
  DL_DMA_clearInterruptStatus(DMA, 1u << ch);
  if (irq) DL_DMA_enableInterrupt(DMA, 1u << ch); else DL_DMA_disableInterrupt(DMA, 1u << ch);
  DL_DMA_enableChannel(DMA, ch);
}
static void dma_start(uint8_t ch, uint32_t trig, uint32_t src, uint32_t dst, int src_inc, uint16_t n) { dma_start_x(ch, trig, src, dst, src_inc, n, 1); }
HAL_StatusTypeDef HAL_UART_Transmit_DMA(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n) {
  if (h->gState != HAL_UART_STATE_READY || n == 0) return HAL_BUSY;
  h->gState = HAL_UART_STATE_BUSY_TX; h->fr_dma_tx = 1; h->TxXferSize = n;
  h->Instance->DMA_TRIG_TX.ICLR = 0xFFFFFFFFu;
  NVIC_EnableIRQ(DMA_INT_IRQn);
  dma_start(0, DMA_UART0_TX_TRIG, (uint32_t)d, (uint32_t)&h->Instance->TXDATA, 1, n);
  DL_UART_Main_enableDMATransmitEvent(h->Instance);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive_DMA(UART_HandleTypeDef *h, uint8_t *d, uint16_t n) {
  if (h->RxState != HAL_UART_STATE_READY || n == 0) return HAL_BUSY;
  h->RxState = HAL_UART_STATE_BUSY_RX; h->fr_dma_rx = 1; h->RxXferSize = n;
  DL_UART_Main_clearInterruptStatus(h->Instance, DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_RX_TIMEOUT_ERROR);
#ifndef FR_BREAK_DMA_STRAY_BYTE   /* build with -DFR_BREAK_DMA_STRAY_BYTE to prove the self-test goes red without the fix */
  /* Cause of the stale first byte: after bytes were received by interrupt, the UART's RX trigger for the DMA (DMA_TRIG_RX.RIS bit 10)
     is latched and writing its ICLR did not clear it (read back 0x400 after); the first time the DMA event is switched on, the DMA makes one
     transfer within a microsecond and reads the empty FIFO (the byte left in the FIFO's ring from four bytes ago). Switch the event
     on with a one-byte throwaway transfer armed and let it take that read, then arm the real transfer with the event left on. */
  static volatile uint8_t stray;
  dma_start_x(1, DMA_UART0_RX_TRIG, (uint32_t)&h->Instance->RXDATA, (uint32_t)&stray, 0, 1, 0);
  DL_UART_Main_enableDMAReceiveEvent(h->Instance, DL_UART_DMA_INTERRUPT_RX);
  delay_cycles(FR_CPUCLK_HZ / 50000u);                    /* 20 us; the stray read came within 1 poll (about a microsecond) */
  DL_DMA_disableChannel(DMA, 1);
  DL_DMA_clearInterruptStatus(DMA, 1u << 1);
  NVIC_ClearPendingIRQ(DMA_INT_IRQn);
  NVIC_EnableIRQ(DMA_INT_IRQn);
  dma_start(1, DMA_UART0_RX_TRIG, (uint32_t)&h->Instance->RXDATA, (uint32_t)d, 0, n);
#else
  NVIC_EnableIRQ(DMA_INT_IRQn);
  dma_start(1, DMA_UART0_RX_TRIG, (uint32_t)&h->Instance->RXDATA, (uint32_t)d, 0, n);
  DL_UART_Main_enableDMAReceiveEvent(h->Instance, DL_UART_DMA_INTERRUPT_RX);
#endif
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Abort(UART_HandleTypeDef *h) {
  DL_UART_Main_disableInterrupt(h->Instance, DL_UART_MAIN_INTERRUPT_TX | DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_EOT_DONE);
  DL_DMA_disableChannel(DMA, 0); DL_DMA_disableChannel(DMA, 1);
  h->gState = h->RxState = HAL_UART_STATE_READY; h->fr_dma_tx = h->fr_dma_rx = 0;
  return HAL_OK;
}
__weak void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_ErrorCallback(UART_HandleTypeDef *h) { (void)h; }

void UART0_IRQHandler(void) {
  UART_HandleTypeDef *h = g_uart[0];
  if (!h) { DL_UART_Main_clearInterruptStatus(UART0, 0xFFFFFFFFu); return; }
  UART_Regs *u = h->Instance;
  switch (DL_UART_Main_getPendingInterrupt(u)) {
    case DL_UART_MAIN_IIDX_TX:
      while (h->TxXferCount && !DL_UART_Main_isTXFIFOFull(u)) { DL_UART_Main_transmitData(u, *h->pTxBuffPtr++); h->TxXferCount--; }
      if (!h->TxXferCount) { DL_UART_Main_disableInterrupt(u, DL_UART_MAIN_INTERRUPT_TX); DL_UART_Main_enableInterrupt(u, DL_UART_MAIN_INTERRUPT_EOT_DONE); }
      break;
    case DL_UART_MAIN_IIDX_EOT_DONE:
      DL_UART_Main_disableInterrupt(u, DL_UART_MAIN_INTERRUPT_EOT_DONE);
      h->gState = HAL_UART_STATE_READY; HAL_UART_TxCpltCallback(h);
      break;
    case DL_UART_MAIN_IIDX_RX:
      while (h->RxXferCount && !DL_UART_Main_isRXFIFOEmpty(u)) { *h->pRxBuffPtr++ = DL_UART_Main_receiveData(u); h->RxXferCount--; }
      if (!h->RxXferCount) { DL_UART_Main_disableInterrupt(u, DL_UART_MAIN_INTERRUPT_RX); h->RxState = HAL_UART_STATE_READY; HAL_UART_RxCpltCallback(h); }
      break;
    default: break;
  }
}

/* ================= DMA vector (UART TX and RX channels) ================= */
void DMA_IRQHandler(void) {
  UART_HandleTypeDef *h = g_uart[0];
  switch (DL_DMA_getPendingInterrupt(DMA)) {
    case DL_DMA_EVENT_IIDX_DMACH0:
      DL_UART_Main_disableDMATransmitEvent(UART0);
      DL_DMA_disableInterrupt(DMA, DL_DMA_INTERRUPT_CHANNEL0);
      if (h) { /* ST's TC fires when the last byte has left the shifter: wait for it, then call back */
        while (DL_UART_Main_isBusy(UART0)) { }
        h->gState = HAL_UART_STATE_READY; h->fr_dma_tx = 0; HAL_UART_TxCpltCallback(h); }
      break;
    case DL_DMA_EVENT_IIDX_DMACH1:
      DL_UART_Main_disableDMAReceiveEvent(UART0, DL_UART_DMA_INTERRUPT_RX);
      DL_DMA_disableInterrupt(DMA, DL_DMA_INTERRUPT_CHANNEL1);
      if (h) { h->RxState = HAL_UART_STATE_READY; h->fr_dma_rx = 0; HAL_UART_RxCpltCallback(h); }
      break;
    default: break;
  }
}

/* ================= I2C (controller, blocking) ================= */
HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *h) {
  I2C_Regs *i = h->Instance;
  if (i != I2C1) return HAL_ERROR;                         /* routed: PB2 SCL, PB3 SDA */
  DL_I2C_reset(i); DL_I2C_enablePower(i); delay_cycles(16);
  DL_GPIO_initPeripheralInputFunctionFeatures(IOMUX_PINCM16, IOMUX_PINCM16_PF_I2C1_SDA, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_initPeripheralInputFunctionFeatures(IOMUX_PINCM15, IOMUX_PINCM15_PF_I2C1_SCL, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_enableHiZ(IOMUX_PINCM16); DL_GPIO_enableHiZ(IOMUX_PINCM15);
  static const DL_I2C_ClockConfig cc = { .clockSel = DL_I2C_CLOCK_BUSCLK, .divideRatio = DL_I2C_CLOCK_DIVIDE_1 };
  DL_I2C_setClockConfig(i, &cc);
  DL_I2C_disableAnalogGlitchFilter(i);
  uint32_t hz = h->Init.ClockSpeed ? h->Init.ClockSpeed : 100000u;   /* ST's Timing register value is not decoded */
  DL_I2C_setTimerPeriod(i, (uint8_t)(FR_CPUCLK_HZ / (10u * hz) - 1u));
  DL_I2C_enableControllerClockStretching(i);
  DL_I2C_setControllerTXFIFOThreshold(i, DL_I2C_TX_FIFO_LEVEL_BYTES_1);
  DL_I2C_setControllerRXFIFOThreshold(i, DL_I2C_RX_FIFO_LEVEL_BYTES_1);
  DL_I2C_enableController(i);
  h->ErrorCode = 0;
  return HAL_OK;
}
#define I2C_FAIL (DL_I2C_INTERRUPT_CONTROLLER_NACK | DL_I2C_INTERRUPT_CONTROLLER_ARBITRATION_LOST)
static HAL_StatusTypeDef i2c_finish(I2C_HandleTypeDef *h, uint32_t t0, uint32_t to, int stop) {
  I2C_Regs *i = h->Instance;
  if (stop) while (DL_I2C_getControllerStatus(i) & DL_I2C_CONTROLLER_STATUS_BUSY_BUS) if (timed_out(t0, to)) return HAL_TIMEOUT;
  return HAL_OK; (void)h;
}
static HAL_StatusTypeDef i2c_write(I2C_HandleTypeDef *h, uint16_t a7, const uint8_t *d, uint16_t n, int stop, uint32_t t0, uint32_t to) {
  I2C_Regs *i = h->Instance; uint16_t sent;
  while (DL_I2C_getControllerStatus(i) & DL_I2C_CONTROLLER_STATUS_BUSY_BUS) if (timed_out(t0, to)) return HAL_TIMEOUT;
  DL_I2C_clearInterruptStatus(i, 0xFFFFFFFFu);
  DL_I2C_flushControllerTXFIFO(i);
  sent = DL_I2C_fillControllerTXFIFO(i, (uint8_t *)d, n);
  DL_I2C_startControllerTransferAdvanced(i, a7, DL_I2C_CONTROLLER_DIRECTION_TX, n, DL_I2C_CONTROLLER_START_ENABLE,
      stop ? DL_I2C_CONTROLLER_STOP_ENABLE : DL_I2C_CONTROLLER_STOP_DISABLE, DL_I2C_CONTROLLER_ACK_ENABLE);
  for (;;) {
    uint32_t r = DL_I2C_getRawInterruptStatus(i, 0xFFFFFFFFu);
    if (r & I2C_FAIL) { h->ErrorCode = HAL_I2C_ERROR_AF; DL_I2C_flushControllerTXFIFO(i); i2c_finish(h, t0, 20, stop); return HAL_ERROR; }
    if (r & DL_I2C_INTERRUPT_CONTROLLER_TX_DONE) break;
    if (sent < n) sent += DL_I2C_fillControllerTXFIFO(i, (uint8_t *)&d[sent], n - sent);
    if (timed_out(t0, to)) return HAL_TIMEOUT;
  }
  return i2c_finish(h, t0, to, stop);
}
static HAL_StatusTypeDef i2c_read(I2C_HandleTypeDef *h, uint16_t a7, uint8_t *d, uint16_t n, uint32_t t0, uint32_t to) {
  I2C_Regs *i = h->Instance; uint16_t got = 0;
  DL_I2C_clearInterruptStatus(i, 0xFFFFFFFFu);
  DL_I2C_startControllerTransfer(i, a7, DL_I2C_CONTROLLER_DIRECTION_RX, n);
  while (got < n) {
    if (DL_I2C_getRawInterruptStatus(i, I2C_FAIL)) { h->ErrorCode = HAL_I2C_ERROR_AF; i2c_finish(h, t0, 20, 1); return HAL_ERROR; }
    if (!DL_I2C_isControllerRXFIFOEmpty(i)) d[got++] = DL_I2C_receiveControllerData(i);
    else if (timed_out(t0, to)) return HAL_TIMEOUT;
  }
  return i2c_finish(h, t0, to, 1);
}
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t to) {
  h->ErrorCode = 0; return i2c_write(h, a >> 1, d, n, 1, uwTick, to);
}
HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t to) {
  h->ErrorCode = 0; return i2c_read(h, a >> 1, d, n, uwTick, to);
}
static uint16_t memaddr(uint8_t *b, uint16_t mem, uint16_t sz) { if (sz == 2) { b[0] = mem >> 8; b[1] = mem & 0xFF; return 2; } b[0] = mem & 0xFF; return 1; }
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *h, uint16_t a, uint16_t mem, uint16_t sz, uint8_t *d, uint16_t n, uint32_t to) {
  uint8_t buf[2 + 256]; if (n > 256) return HAL_ERROR;      /* one burst: address bytes then data */
  uint16_t k = memaddr(buf, mem, sz); memcpy(buf + k, d, n);
  h->ErrorCode = 0; return i2c_write(h, a >> 1, buf, k + n, 1, uwTick, to);
}
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h, uint16_t a, uint16_t mem, uint16_t sz, uint8_t *d, uint16_t n, uint32_t to) {
  uint8_t buf[2]; uint16_t k = memaddr(buf, mem, sz); uint32_t t0 = uwTick;
  h->ErrorCode = 0;
  HAL_StatusTypeDef s = i2c_write(h, a >> 1, buf, k, 0, t0, to);   /* no STOP: the read starts with a repeated start */
  if (s != HAL_OK) return s;
  return i2c_read(h, a >> 1, d, n, t0, to);
}
HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *h, uint16_t a, uint32_t trials, uint32_t to) {
  uint8_t z = 0;
  for (uint32_t t = 0; t < trials; t++) { h->ErrorCode = 0; if (i2c_write(h, a >> 1, &z, 0 + 1, 1, uwTick, to) == HAL_OK) return HAL_OK; }
  return HAL_ERROR;
}

/* ================= SPI (controller, blocking) ================= */
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef *h) {
  SPI_Regs *s = h->Instance;
  if (s != SPI1) return HAL_ERROR;                         /* routed: PB9 SCLK, PB8 PICO, PB7 POCI; chip select stays a GPIO */
  DL_SPI_reset(s); DL_SPI_enablePower(s); delay_cycles(16);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM26, IOMUX_PINCM26_PF_SPI1_SCLK);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM25, IOMUX_PINCM25_PF_SPI1_PICO);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM24, IOMUX_PINCM24_PF_SPI1_POCI);
  static const DL_SPI_ClockConfig cc = { .clockSel = DL_SPI_CLOCK_BUSCLK, .divideRatio = DL_SPI_CLOCK_DIVIDE_RATIO_1 };
  DL_SPI_setClockConfig(s, &cc);
  DL_SPI_Config c = { .mode = DL_SPI_MODE_CONTROLLER, .frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL0_PHA0, .parity = DL_SPI_PARITY_NONE,
                      .dataSize = DL_SPI_DATA_SIZE_8, .bitOrder = h->Init.FirstBit ? DL_SPI_BIT_ORDER_LSB_FIRST : DL_SPI_BIT_ORDER_MSB_FIRST, .chipSelectPin = DL_SPI_CHIP_SELECT_0 };
  if (h->Init.CLKPolarity == 0 && h->Init.CLKPhase == 1) c.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL0_PHA1;
  if (h->Init.CLKPolarity == 1 && h->Init.CLKPhase == 0) c.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL1_PHA0;
  if (h->Init.CLKPolarity == 1 && h->Init.CLKPhase == 1) c.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL1_PHA1;
  DL_SPI_init(s, &c);
  uint32_t pre = h->Init.BaudRatePrescaler ? h->Init.BaudRatePrescaler : 8u;
  DL_SPI_setBitRateSerialClockDivider(s, pre / 2u - 1u);    /* f = 32 MHz / (2 * (SCR + 1)): ST's divides a different bus clock */
  DL_SPI_enable(s);
  h->ErrorCode = 0;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n, uint32_t to) {
  uint32_t t0 = uwTick;
  for (uint16_t k = 0; k < n; k++) {
    DL_SPI_transmitData8(h->Instance, tx ? tx[k] : 0xFFu);
    while (DL_SPI_isRXFIFOEmpty(h->Instance)) if (timed_out(t0, to)) return HAL_TIMEOUT;
    uint8_t b = DL_SPI_receiveData8(h->Instance); if (rx) rx[k] = b;
  }
  while (DL_SPI_isBusy(h->Instance)) if (timed_out(t0, to)) return HAL_TIMEOUT;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) { return HAL_SPI_TransmitReceive(h, d, 0, n, to); }
HAL_StatusTypeDef HAL_SPI_Receive(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) { return HAL_SPI_TransmitReceive(h, 0, d, n, to); }

/* ================= ADC ================= */
static const uint8_t adc_pa[4] = { 27, 26, 25, 24 };
HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *h) {
  DL_ADC12_reset(h->Instance); DL_ADC12_enablePower(h->Instance); delay_cycles(16);
  static const DL_ADC12_ClockConfig cc = { .clockSel = DL_ADC12_CLOCK_ULPCLK, .freqRange = DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32, .divideRatio = DL_ADC12_CLOCK_DIVIDE_8 };
  DL_ADC12_setClockConfig(h->Instance, &cc);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c) {
  if (c->Channel > 3) return HAL_ERROR;
  DL_GPIO_initPeripheralAnalogFunction(FR_PINCM_A[adc_pa[c->Channel]] - 1);
  DL_ADC12_disableConversions(h->Instance);
  DL_ADC12_configConversionMem(h->Instance, DL_ADC12_MEM_IDX_0, c->Channel, DL_ADC12_REFERENCE_VOLTAGE_VDDA,
      DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED,
      DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
  DL_ADC12_setPowerDownMode(h->Instance, DL_ADC12_POWER_DOWN_MODE_MANUAL);
  DL_ADC12_setSampleTime0(h->Instance, c->SamplingTime ? c->SamplingTime : ADC_SAMPLETIME_DEFAULT);
  DL_ADC12_enableConversions(h->Instance);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h) { DL_ADC12_startConversion(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t to) {
  uint32_t t0 = uwTick;
  while (DL_ADC12_isConversionsEnabled(h->Instance) && (DL_ADC12_getStatus(h->Instance) & ADC12_STATUS_BUSY_ACTIVE)) if (timed_out(t0, to)) return HAL_TIMEOUT;
  return HAL_OK;
}
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h) { return DL_ADC12_getMemResult(h->Instance, DL_ADC12_MEM_IDX_0); }
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *h) { DL_ADC12_stopConversion(h->Instance); DL_ADC12_enableConversions(h->Instance); return HAL_OK; }

/* ================= TIM ================= */
static TIM_HandleTypeDef *g_tim0;
static void tim_clock(TIM_HandleTypeDef *h) {
  /* ST: counter clock = bus / (PSC + 1), PSC up to 65535. Here an 8-bit prescaler (1 to 256) times a divider (1 to 8): 2048 at most. */
  uint32_t div = h->Init.Prescaler + 1u, d8 = 1u;
  h->fr_period = h->Init.Period;
  if (div > 2048u) {                                       /* fold the excess into the period: same total counts, coarser steps */
    uint64_t total = (uint64_t)div * (h->Init.Period + 1u);
    h->fr_period = (uint32_t)(total / 2048u) - 1u; div = 2048u;
  }
  while (div > 256u && d8 < 8u) { d8++; div = (h->Init.Prescaler + 1u + d8 - 1u) / d8; if (h->Init.Prescaler + 1u > 2048u) div = 2048u / d8; }
  DL_TimerG_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = (DL_TIMER_CLOCK_DIVIDE)(d8 - 1u), .prescale = (uint8_t)(div - 1u) };
  DL_TimerG_setClockConfig(h->Instance, &cc);
}
HAL_StatusTypeDef HAL_TIM_Base_Init(TIM_HandleTypeDef *h) {
  if (h->Instance == TIMG0) g_tim0 = h;
  DL_TimerG_reset(h->Instance); DL_TimerG_enablePower(h->Instance); delay_cycles(16);
  tim_clock(h);
  DL_TimerG_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = h->fr_period, .startTimer = DL_TIMER_STOP };   /* load = ARR: same N+1 counts */
  DL_TimerG_initTimerMode(h->Instance, &tc);
  DL_TimerG_enableClock(h->Instance);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *h) { DL_TimerG_startCounter(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *h) {
  DL_TimerG_clearInterruptStatus(h->Instance, DL_TIMERG_INTERRUPT_ZERO_EVENT);
  DL_TimerG_enableInterrupt(h->Instance, DL_TIMERG_INTERRUPT_ZERO_EVENT);
  if (h->Instance == TIMG0) NVIC_EnableIRQ(TIMG0_INT_IRQn);
  DL_TimerG_startCounter(h->Instance); return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Base_Stop(TIM_HandleTypeDef *h) { DL_TimerG_stopCounter(h->Instance); return HAL_OK; }
__weak void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; }
void TIMG0_IRQHandler(void) {
  if (DL_TimerG_getPendingInterrupt(TIMG0) == DL_TIMERG_IIDX_ZERO) { if (g_tim0) HAL_TIM_PeriodElapsedCallback(g_tim0); }
}
/* the handle for the callback is the one passed to Base_Init for TIMG0 */

HAL_StatusTypeDef HAL_TIM_PWM_Init(TIM_HandleTypeDef *h) {
  if (h->Instance != TIMG7) return HAL_ERROR;              /* routed: CC0 on PA26, CC1 on PA27 */
  DL_TimerG_reset(h->Instance); DL_TimerG_enablePower(h->Instance); delay_cycles(16);
  tim_clock(h);
  DL_TimerG_PWMConfig pc = { .period = h->fr_period, .pwmMode = DL_TIMER_PWM_MODE_EDGE_ALIGN, .isTimerWithFourCC = false, .startTimer = DL_TIMER_STOP };
  DL_TimerG_initPWMMode(h->Instance, &pc);
  h->fr_pwm = 1;
  DL_TimerG_enableClock(h->Instance);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_PWM_ConfigChannel(TIM_HandleTypeDef *h, TIM_OC_InitTypeDef *oc, uint32_t ch) {
  uint32_t idx = ch == TIM_CHANNEL_2 ? 1u : 0u;
  if (idx == 0) DL_TimerG_setCounterControl(h->Instance, DL_TIMER_CZC_CCCTL0_ZCOND, DL_TIMER_CAC_CCCTL0_ACOND, DL_TIMER_CLC_CCCTL0_LCOND);
  DL_TimerG_setCaptureCompareOutCtl(h->Instance, DL_TIMER_CC_OCTL_INIT_VAL_LOW,
      oc->OCPolarity ? DL_TIMER_CC_OCTL_INV_OUT_ENABLED : DL_TIMER_CC_OCTL_INV_OUT_DISABLED, DL_TIMER_CC_OCTL_SRC_FUNCVAL, idx);
  DL_TimerG_setCaptCompUpdateMethod(h->Instance, DL_TIMER_CC_UPDATE_METHOD_IMMEDIATE, idx);
  fr_tim_set_compare(h, ch, oc->Pulse);
  return HAL_OK;
}
void fr_tim_set_compare(TIM_HandleTypeDef *h, uint32_t ch, uint32_t pulse) {
  /* edge-aligned PWM counts down and the pin is high while the counter is above the compare value: ST's pulse is the high time */
  uint32_t cc = pulse >= h->fr_period ? 0u : h->fr_period - pulse;
  DL_TimerG_setCaptureCompareValue(h->Instance, cc, ch == TIM_CHANNEL_2 ? DL_TIMER_CC_1_INDEX : DL_TIMER_CC_0_INDEX);
}
uint32_t fr_tim_get_compare(TIM_HandleTypeDef *h, uint32_t ch) {
  uint32_t cc = DL_TimerG_getCaptureCompareValue(h->Instance, ch == TIM_CHANNEL_2 ? DL_TIMER_CC_1_INDEX : DL_TIMER_CC_0_INDEX);
  return h->fr_period - cc;
}
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *h, uint32_t ch) {
  if (ch == TIM_CHANNEL_2) { DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM60, IOMUX_PINCM60_PF_TIMG7_CCP1); DL_GPIO_enableOutput(GPIOA, 1u << 27); IOMUX->SECCFG.PINCM[59] |= IOMUX_PINCM_INENA_ENABLE; DL_TimerG_setCCPDirection(h->Instance, DL_TIMER_CC0_OUTPUT | DL_TIMER_CC1_OUTPUT); }
  else { DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM59, IOMUX_PINCM59_PF_TIMG7_CCP0); DL_GPIO_enableOutput(GPIOA, 1u << 26); IOMUX->SECCFG.PINCM[58] |= IOMUX_PINCM_INENA_ENABLE; DL_TimerG_setCCPDirection(h->Instance, DL_TIMER_CC0_OUTPUT | DL_TIMER_CC1_OUTPUT); }
  DL_TimerG_startCounter(h->Instance);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *h, uint32_t ch) { (void)ch; DL_TimerG_stopCounter(h->Instance); return HAL_OK; }

/* ================= flash ================= */
static uint32_t g_flash_err;
HAL_StatusTypeDef HAL_FLASH_Unlock(void) { return HAL_OK; }          /* DriverLib unprotects the sector it is about to change */
HAL_StatusTypeDef HAL_FLASH_Lock(void) { return HAL_OK; }
uint32_t HAL_FLASH_GetError(void) { return g_flash_err; }
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *pageError) {
  for (uint32_t p = 0; p < e->NbPages; p++) {
    uint32_t a = FLASH_BASE + (e->Page + p) * FLASH_PAGE_SIZE;
    DL_FlashCTL_executeClearStatus(FLASHCTL);
    DL_FlashCTL_unprotectSector(FLASHCTL, a, DL_FLASHCTL_REGION_SELECT_MAIN);
    if (DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, a, DL_FLASHCTL_COMMAND_SIZE_SECTOR) != DL_FLASHCTL_COMMAND_STATUS_PASSED) {
      g_flash_err = 1; if (pageError) *pageError = e->Page + p; return HAL_ERROR; }
  }
  if (pageError) *pageError = 0xFFFFFFFFu;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t addr, uint64_t data) {
  (void)type;
  if (addr & 7u) { g_flash_err = 2; return HAL_ERROR; }                 /* 64-bit alignment, as on ST's G0 and L4 */
  uint32_t w[2] = { (uint32_t)data, (uint32_t)(data >> 32) };
  DL_FlashCTL_executeClearStatus(FLASHCTL);
  DL_FlashCTL_unprotectSector(FLASHCTL, addr, DL_FLASHCTL_REGION_SELECT_MAIN);
  if (DL_FlashCTL_programMemoryFromRAM64WithECCGenerated(FLASHCTL, addr, w) != DL_FLASHCTL_COMMAND_STATUS_PASSED) { g_flash_err = 3; return HAL_ERROR; }
  return HAL_OK;
}

/* ================= IWDG on WWDT0 ================= */
HAL_StatusTypeDef HAL_IWDG_Init(IWDG_HandleTypeDef *h) {
  /* ST: timeout = Reload * Prescaler / 32 kHz. Here the period is a power of two of 32.768 kHz cycles: the next one up is taken. */
  uint32_t cycles = (h->Init.Reload + 1u) * (h->Init.Prescaler ? h->Init.Prescaler : 4u);
  DL_WWDT_TIMER_PERIOD p = DL_WWDT_TIMER_PERIOD_6_BITS;
  static const struct { uint32_t c; DL_WWDT_TIMER_PERIOD p; } tab[] = {
    { 64, DL_WWDT_TIMER_PERIOD_6_BITS }, { 256, DL_WWDT_TIMER_PERIOD_8_BITS }, { 1024, DL_WWDT_TIMER_PERIOD_10_BITS },
    { 4096, DL_WWDT_TIMER_PERIOD_12_BITS }, { 32768, DL_WWDT_TIMER_PERIOD_15_BITS }, { 262144, DL_WWDT_TIMER_PERIOD_18_BITS },
    { 2097152, DL_WWDT_TIMER_PERIOD_21_BITS }, { 33554432, DL_WWDT_TIMER_PERIOD_25_BITS } };
  p = tab[7].p;
  for (unsigned i = 0; i < 8; i++) if (cycles <= tab[i].c) { p = tab[i].p; break; }
  DL_WWDT_reset(WWDT0); DL_WWDT_enablePower(WWDT0); delay_cycles(16);
  DL_WWDT_initWatchdogMode(WWDT0, DL_WWDT_CLOCK_DIVIDE_1, p, DL_WWDT_STOP_IN_SLEEP, DL_WWDT_WINDOW_PERIOD_0, DL_WWDT_WINDOW_PERIOD_0);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_IWDG_Refresh(IWDG_HandleTypeDef *h) { (void)h; DL_WWDT_restart(WWDT0); return HAL_OK; }

/* ================= shared GPIO vector ================= */
void GROUP1_IRQHandler(void) {
  switch (DL_Interrupt_getPendingGroup(DL_INTERRUPT_GROUP_1)) {
    case DL_INTERRUPT_GROUP1_IIDX_GPIOA: gpio_irq(GPIOA); break;
    case DL_INTERRUPT_GROUP1_IIDX_GPIOB: gpio_irq(GPIOB); break;
    default: break;
  }
}

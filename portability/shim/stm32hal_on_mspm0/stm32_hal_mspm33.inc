/* STM32 HAL on MSPM33 DriverLib: the body of stm32_hal_mspm0.c for the LP-MSPM33C321A (Cortex-M33). Included by stm32_hal_mspm0.c when
   __MSPM33C321A__ is defined. Checked against MSPM33 SDK 1.04.00.00 headers. What differs from the MSPM0 body:
   - GPIO ports A, B and C, each with its own vector (GPIOA_IRQHandler, GPIOB_IRQHandler, GPIOC_IRQHandler);
   - the console UART is UC12 (UNICOMM, PA10 TX PINCM21, PA11 RX PINCM22); DriverLib's DL_UART_Main_* names are aliases of DL_UART_*;
   - nine timers with their own vectors, one per ST timer; DMA0 (4 channels, 2 full) carries the UART and memory transfers;
   - SPI (UC2, controller) and ADC (HSADC, polled) are mapped; I2C, flash and the watchdog are not yet: their calls return HAL_ERROR (builds only). */
#include "boards/mspm33c321a/fr_pincm.h"

volatile uint32_t uwTick;
__weak void HAL_IncTick(void) { uwTick += uwTickFreq; fr_rtc_poll(); }
__weak uint32_t HAL_GetTick(void) { return uwTick; }
__attribute__((weak)) void SysTick_Handler(void) { HAL_IncTick(); }
__weak void HAL_Delay(uint32_t ms) { uint32_t t0 = uwTick, wait = ms; if (wait < HAL_MAX_DELAY) wait += uwTickFreq; while ((uint32_t)(uwTick - t0) < wait) { } }   /* ST's form: HAL_MAX_DELAY is not incremented, so it waits 2^32 - 1 ticks instead of returning at once */
/* ST's priority grouping: the M33 here implements 6 priority bits (__NVIC_PRIO_BITS = 6, 64 levels); the MSPM0 has 2. HAL_NVIC_SetPriority(irq, preempt, sub) packs the
   pre-empt level above the sub-priority as the chosen grouping says (NVIC_EncodePriority). ST's NVIC_PRIORITYGROUP_4 (value 3) gives 16 pre-empt levels and 4 sub-levels,
   so every priority an M4 program passes (0 to 15) keeps its meaning. */
static uint32_t fr_prio_group = 0;                      /* the last grouping set */
void HAL_NVIC_SetPriorityGrouping(uint32_t group) { fr_prio_group = group & 7u; NVIC_SetPriorityGrouping(fr_prio_group); }
uint32_t HAL_NVIC_GetPriorityGrouping(void) { return NVIC_GetPriorityGrouping(); }
void HAL_NVIC_SetPriority(IRQn_Type irq, uint32_t p, uint32_t s) {
  uint32_t v = NVIC_EncodePriority(NVIC_GetPriorityGrouping(), p, s);
  if (irq == FR_IRQ_EXTI) { NVIC_SetPriority(GPIOA_INT_IRQn, v); NVIC_SetPriority(GPIOB_INT_IRQn, v); NVIC_SetPriority(GPIOC_INT_IRQn, v); }
  else if (irq >= (IRQn_Type)-15) NVIC_SetPriority(irq, v);                  /* FR_IRQ_NONE and the other markers are not interrupts */
}
void HAL_NVIC_GetPriority(IRQn_Type irq, uint32_t group, uint32_t *p, uint32_t *s) { NVIC_DecodePriority(NVIC_GetPriority(irq), group, p, s); }
__attribute__((weak)) void Error_Handler(void) { __disable_irq(); for (;;) { } }

static uint32_t timed_out(uint32_t t0, uint32_t timeout) {
  return timeout != HAL_MAX_DELAY && ((uint32_t)(uwTick - t0) > timeout);
}

HAL_StatusTypeDef HAL_Init(void) {
  fr_clk_init();                                             /* the clock the chip came up with (SysConfig's), read from its registers */
  DL_GPIO_reset(GPIOA); DL_GPIO_reset(GPIOB); DL_GPIO_reset(GPIOC);
  DL_GPIO_enablePower(GPIOA); DL_GPIO_enablePower(GPIOB); DL_GPIO_enablePower(GPIOC);
  delay_cycles(FR_PWREN_CYCLES);
  HAL_NVIC_SetPriorityGrouping(3u);                          /* ST's HAL_Init does the same on F4, L4, U5 and G4: NVIC_PRIORITYGROUP_4 */
  HAL_InitTick(3u);
  HAL_MspInit();
  return HAL_OK;
}

/* ================= GPIO and EXTI ================= */
static GPIO_TypeDef *const g_port[3] = { 0, 0, 0 };
static int pincm_of(GPIO_TypeDef *port, int pin) {
  if (!port) return -1;
  return (port == GPIOA ? FR_PINCM_A[pin] : port == GPIOB ? FR_PINCM_B[pin] : FR_PINCM_C[pin]) - 1;
}
void fr_nvic_enable(int irq) { if (irq == (int)FR_IRQ_EXTI) { NVIC_EnableIRQ(GPIOA_INT_IRQn); NVIC_EnableIRQ(GPIOB_INT_IRQn); NVIC_EnableIRQ(GPIOC_INT_IRQn); } else if (irq >= 0) NVIC_EnableIRQ((IRQn_Type)irq); }
void fr_nvic_disable(int irq) { if (irq == (int)FR_IRQ_EXTI) { NVIC_DisableIRQ(GPIOA_INT_IRQn); NVIC_DisableIRQ(GPIOB_INT_IRQn); NVIC_DisableIRQ(GPIOC_INT_IRQn); } else if (irq >= 0) NVIC_DisableIRQ((IRQn_Type)irq); }
static IRQn_Type gpio_irqn(GPIO_TypeDef *p) { return p == GPIOA ? GPIOA_INT_IRQn : p == GPIOB ? GPIOB_INT_IRQn : GPIOC_INT_IRQn; }

void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *in) {
  if (fr_st_init_split(port, in)) return;
  if (!port) return;
  (void)g_port;
  for (int pin = 0; pin < 32; pin++) {
    uint32_t m = 1u << pin;
    if (!(in->Pin & m)) continue;
    int pc = pincm_of(port, pin);
    if (pc < 0) continue;                                    /* pin not on this package */
    if (port == GPIOA && pin == 21) continue;                /* PA21 is VREF- on this LaunchPad: never driven (mspm33c321a/AGENTS.md) */
    uint32_t res = in->Pull == GPIO_PULLUP ? DL_GPIO_RESISTOR_PULL_UP
                 : in->Pull == GPIO_PULLDOWN ? DL_GPIO_RESISTOR_PULL_DOWN : DL_GPIO_RESISTOR_NONE;
    switch (in->Mode & 0xFFu) {
      case GPIO_MODE_OUTPUT_PP:
      case GPIO_MODE_OUTPUT_OD:
        DL_GPIO_initDigitalOutputFeatures(pc, DL_GPIO_INVERSION_DISABLE, res, DL_GPIO_DRIVE_STRENGTH_LOW, DL_GPIO_HIZ_DISABLE);
        if ((in->Mode & 0xFFu) == GPIO_MODE_OUTPUT_OD) DL_GPIO_enableHiZ(pc);
        DL_GPIO_enableOutput(port, m);
        IOMUX->SECCFG.PINCM[pc] |= IOMUX_PINCM_INENA_ENABLE;  /* input buffer stays on so the pin can be read back, as on ST's ODR/IDR pair */
        break;
      case GPIO_MODE_ANALOG:
        DL_GPIO_initPeripheralAnalogFunction(pc);
        break;
      case GPIO_MODE_AF_PP:
      case GPIO_MODE_AF_OD:
        break;
      default:
        DL_GPIO_initDigitalInputFeatures(pc, DL_GPIO_INVERSION_DISABLE, res, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
        DL_GPIO_disableOutput(port, m);   /* every input and EXTI/EVT mode turns the output driver off, as on ST: the input features rewrite PINCM only, so a pin that was an output kept driving its pad */
        break;
    }
    if (in->Mode & 0x10000000u) {                            /* EXTI: edge select, then arm */
      uint32_t edge = (in->Mode >> 20) & 3u;
      volatile uint32_t *pol = pin < 16 ? &port->POLARITY15_0 : &port->POLARITY31_16;
      int sh = (pin & 15) * 2;
      *pol = (*pol & ~(3u << sh)) | (edge << sh);
      if (!DL_GPIO_getEnabledInterrupts(port, m)) DL_GPIO_clearInterruptStatus(port, m);   /* a pin not yet armed drops the edge its own pad change made; an armed pin keeps its edge, so a second Init that changes the pull (the pad moves) still raises the interrupt, as on ST where the pending flag survives a re-init */
      DL_GPIO_enableInterrupt(port, m);
    }
  }
}
void HAL_GPIO_DeInit(GPIO_TypeDef *port, uint32_t pin) {
  if (!port) return;
  DL_GPIO_disableInterrupt(port, pin); DL_GPIO_disableOutput(port, pin);
  for (int i = 0; i < 32; i++) if ((pin >> i) & 1u) { int pc = pincm_of(port, i); if (pc >= 0 && !(port == GPIOA && i == 21)) IOMUX->SECCFG.PINCM[pc] = 0; }
}
#ifdef FR_TRACE_GPIO
static UART_HandleTypeDef *g_uart_open(void);
void fr_trace(const char *fmt, unsigned v);
static void gtrace(const char *what) { char b[40]; char *o = b; const char *p = "GPIO_LED "; while (*p) *o++ = *p++; while (*what) *o++ = *what++; *o = 0; (void)g_uart_open(); fr_trace(b, uwTick); }
#define GTRACE(p, pin, what) do { if ((p) == GPIOC && ((pin) & GPIO_PIN_27)) gtrace(what); } while (0)   /* a build option for the example runs: every write to the LED pin is one console line "GPIO_LED <what> t=<tick>"; the console UART is opened at the first one */
#else
#define GTRACE(p, pin, what) ((void)0)
#endif
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint32_t pin, GPIO_PinState s) {
  fr_st_remap1(&p, &pin);
  if (!p) return;
  GTRACE(p, pin, s ? "set" : "clear");
  if (p == GPIOA) pin &= ~(1u << 21);                        /* PA21 stays an input */
  if (s) DL_GPIO_setPins(p, pin); else DL_GPIO_clearPins(p, pin);
}
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint32_t pin) { fr_st_remap1(&p, &pin); if (!p) return GPIO_PIN_RESET; return DL_GPIO_readPins(p, pin) ? GPIO_PIN_SET : GPIO_PIN_RESET; }
void HAL_GPIO_TogglePin(GPIO_TypeDef *p, uint32_t pin) { fr_st_remap1(&p, &pin); if (p) { if (p == GPIOA) pin &= ~(1u << 21); GTRACE(p, pin, "toggle"); DL_GPIO_togglePins(p, pin); } }

__weak void HAL_GPIO_EXTI_Callback(uint16_t pin) { (void)pin; }
__weak void HAL_GPIO_EXTI_Rising_Callback(uint16_t pin) { (void)pin; }
__weak void HAL_GPIO_EXTI_Falling_Callback(uint16_t pin) { (void)pin; }
void HAL_GPIO_EXTI_IRQHandler(uint16_t pin) { (void)pin; }

static void gpio_irq(GPIO_TypeDef *port) {
  uint32_t st = DL_GPIO_getEnabledInterruptStatus(port, 0xFFFFFFFFu);
  DL_GPIO_clearInterruptStatus(port, st);
  for (int i = 0; i < 16; i++) if ((st >> i) & 1u) {         /* pins 16 to 31 do not fit ST's uint16_t: not reported */
    uint16_t pin = (uint16_t)(1u << i);
    if (DL_GPIO_readPins(port, pin)) HAL_GPIO_EXTI_Rising_Callback(pin); else HAL_GPIO_EXTI_Falling_Callback(pin);
    HAL_GPIO_EXTI_Callback(pin);
  }
}
void GPIOA_IRQHandler(void) { gpio_irq(GPIOA); }
void GPIOB_IRQHandler(void) { gpio_irq(GPIOB); }
void GPIOC_IRQHandler(void) { gpio_irq(GPIOC); }

/* ================= UART (UC12 on PA10 and PA11) ================= */
#define FR_DMA DMA0
#define FR_DMA_UART_TX_TRIG DMA0_UC12_TX_TRIG
#define FR_DMA_UART_RX_TRIG DMA0_UC12_RX_TRIG
static UART_HandleTypeDef *g_uart[4];
static int uart_idx(USART_TypeDef *u) { return u == FR_UART0 ? 0 : 1; }
#ifdef FR_TRACE_GPIO
static UART_HandleTypeDef *g_uart_open(void) {          /* the trace console: 115200 8N1 on the backchannel, opened here when the program has not opened its own */
  static UART_HandleTypeDef tu = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
  if (!g_uart[0]) HAL_UART_Init(&tu);
  return g_uart[0];
}
#endif

HAL_StatusTypeDef HAL_UART_Init(UART_HandleTypeDef *h) {
  if (h->Instance != FR_UART0) return HAL_ERROR;         /* only the backchannel UART's pins are routed in this shim */
  h->ReceptionType = 0;                                       /* as ST: a handle on the stack may hold anything here, and fr_uart_rx_done picks the callback by it */
  HAL_UART_MspInit(h);
  UNICOMM_Inst_Regs *u = FR_DLUART(h->Instance);
  DL_UART_Main_reset(u); DL_UART_Main_enablePower(u); delay_cycles(FR_PWREN_CYCLES);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM21, IOMUX_PINCM21_PF_UC12_TX);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM22, IOMUX_PINCM22_PF_UC12_RX);
  static DL_UART_Main_ClockConfig cc = { .clockSel = DL_UART_MAIN_CLOCK_BUSCLK, .divideRatio = DL_UART_MAIN_CLOCK_DIVIDE_RATIO_1 };
  DL_UART_Main_setClockConfig(u, &cc);
  DL_UART_Main_Config c = { .mode = DL_UART_MAIN_MODE_NORMAL, .direction = DL_UART_MAIN_DIRECTION_TX_RX, .flowControl = DL_UART_MAIN_FLOW_CONTROL_NONE,
    .parity = h->Init.Parity == UART_PARITY_EVEN ? DL_UART_MAIN_PARITY_EVEN : h->Init.Parity == UART_PARITY_ODD ? DL_UART_MAIN_PARITY_ODD : DL_UART_MAIN_PARITY_NONE,
    .wordLength = h->Init.WordLength == UART_WORDLENGTH_7B ? DL_UART_MAIN_WORD_LENGTH_7_BITS : DL_UART_MAIN_WORD_LENGTH_8_BITS,
    .stopBits = h->Init.StopBits == UART_STOPBITS_2 ? DL_UART_MAIN_STOP_BITS_TWO : DL_UART_MAIN_STOP_BITS_ONE };
  DL_UART_Main_init(u, &c);
  DL_UART_Main_setOversampling(u, DL_UART_OVERSAMPLING_RATE_16X);
  uint32_t baud = h->Init.BaudRate ? h->Init.BaudRate : 115200u;
  uint32_t x = (FR_BUSCLK_HZ * 4u + baud / 2u) / baud;     /* divisor in 1/64 units: clk / (16 * baud) * 64 */
  DL_UART_Main_setBaudRateDivisor(u, x >> 6, x & 63u);
  DL_UART_Main_enableFIFOs(u);
  DL_UART_Main_setRXFIFOThreshold(u, DL_UART_RX_FIFO_LEVEL_ONE_ENTRY);
  DL_UART_Main_setTXFIFOThreshold(u, DL_UART_TX_FIFO_LEVEL_EMPTY);
  DL_UART_Main_enable(u);
  h->gState = h->RxState = HAL_UART_STATE_READY; h->ErrorCode = 0;
  g_uart[uart_idx(h->Instance)] = h;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n, uint32_t to) {
  uint32_t t0 = uwTick;
  if (!h || !d || !n) return HAL_ERROR;                    /* ST: a NULL buffer or length 0 is HAL_ERROR (as in stm32_hal_mspm0.c) */
  for (uint16_t i = 0; i < n; i++) {
    while (DL_UART_Main_isTXFIFOFull(FR_DLUART(h->Instance))) if (timed_out(t0, to)) return HAL_TIMEOUT;
    DL_UART_Main_transmitData(FR_DLUART(h->Instance), d[i]);
  }
  while (DL_UART_Main_isBusy(FR_DLUART(h->Instance))) if (timed_out(t0, to)) return HAL_TIMEOUT;   /* ST waits for TC */
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive(UART_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) {
  uint32_t t0 = uwTick;
  for (uint16_t i = 0; i < n; i++) {
    while (DL_UART_Main_isRXFIFOEmpty(FR_DLUART(h->Instance))) if (timed_out(t0, to)) return HAL_TIMEOUT;
    d[i] = DL_UART_Main_receiveData(FR_DLUART(h->Instance));
  }
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n) {
  if (!h) return HAL_ERROR;
  if (h->gState != HAL_UART_STATE_READY) return HAL_BUSY;
  if (!d || !n) return HAL_ERROR;
  h->gState = HAL_UART_STATE_BUSY_TX; h->pTxBuffPtr = d; h->TxXferSize = n; h->TxXferCount = n;
  DL_UART_Main_clearInterruptStatus(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_EOT_DONE);   /* a blocking or DMA send leaves the raw flag set */
  NVIC_EnableIRQ(FR_UART_IRQn);
  DL_UART_Main_enableInterrupt(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_TX);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *h, uint8_t *d, uint16_t n) {
  if (!h) return HAL_ERROR;
  if (h->RxState != HAL_UART_STATE_READY) return HAL_BUSY;
  if (!d || !n) return HAL_ERROR;
  h->RxState = HAL_UART_STATE_BUSY_RX; h->pRxBuffPtr = d; h->RxXferSize = n; h->RxXferCount = n;
  NVIC_EnableIRQ(FR_UART_IRQn);
  DL_UART_Main_enableInterrupt(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_RX);
  return HAL_OK;
}
/* DMA: channel 0 moves UART TX, channel 1 moves UART RX; both single transfers of n bytes, no circular mode */
static void dma_start_x(uint8_t ch, uint32_t trig, uint32_t src, uint32_t dst, int src_inc, uint16_t n, int irq) {
  DL_DMA_Config c = { .trigger = (uint8_t)trig, .triggerType = DL_DMA_TRIGGER_TYPE_EXTERNAL, .transferMode = DL_DMA_SINGLE_TRANSFER_MODE,
    .extendedMode = DL_DMA_NORMAL_MODE, .srcWidth = DL_DMA_WIDTH_BYTE, .destWidth = DL_DMA_WIDTH_BYTE,
    .srcIncrement = src_inc ? DL_DMA_ADDR_INCREMENT : DL_DMA_ADDR_UNCHANGED, .destIncrement = src_inc ? DL_DMA_ADDR_UNCHANGED : DL_DMA_ADDR_INCREMENT };
  DL_DMA_initChannel(FR_DMA, ch, &c);
  DL_DMA_setSrcAddr(FR_DMA, ch, src); DL_DMA_setDestAddr(FR_DMA, ch, dst);
  DL_DMA_setTransferSize(FR_DMA, ch, n);
  DL_DMA_clearInterruptStatus(FR_DMA, 1u << ch);
  if (irq) DL_DMA_enableInterrupt(FR_DMA, 1u << ch); else DL_DMA_disableInterrupt(FR_DMA, 1u << ch);
  DL_DMA_enableChannel(FR_DMA, ch);
}
static void dma_start(uint8_t ch, uint32_t trig, uint32_t src, uint32_t dst, int src_inc, uint16_t n) { dma_start_x(ch, trig, src, dst, src_inc, n, 1); }
HAL_StatusTypeDef HAL_UART_Transmit_DMA(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n) {
  if (h->gState != HAL_UART_STATE_READY || n == 0) return HAL_BUSY;
  h->gState = HAL_UART_STATE_BUSY_TX; h->fr_dma_tx = 1; h->TxXferSize = n;
  NVIC_EnableIRQ(DMA0_INT_IRQn);
  dma_start(0, FR_DMA_UART_TX_TRIG, (uint32_t)d, (uint32_t)&h->Instance->TDR, 1, n);
  DL_UART_Main_enableDMATransmitEvent(FR_DLUART(h->Instance));
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive_DMA(UART_HandleTypeDef *h, uint8_t *d, uint16_t n) {
  if (h->RxState != HAL_UART_STATE_READY || n == 0) return HAL_BUSY;
  h->RxState = HAL_UART_STATE_BUSY_RX; h->fr_dma_rx = 1; h->RxXferSize = n;
  DL_UART_Main_clearInterruptStatus(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_RX_TIMEOUT_ERROR);
  /* the stale first byte seen on the MSPM0 (a latched RX trigger makes one early transfer): the same one-byte throwaway transfer absorbs it here */
  static volatile uint8_t stray;
  dma_start_x(1, FR_DMA_UART_RX_TRIG, (uint32_t)&h->Instance->RDR, (uint32_t)&stray, 0, 1, 0);
  DL_UART_Main_enableDMAReceiveEvent(FR_DLUART(h->Instance), DL_UART_DMA_INTERRUPT_RX);
  delay_cycles(FR_CPUCLK_HZ / 50000u);                    /* 20 us */
  DL_DMA_disableChannel(FR_DMA, 1);
  DL_DMA_clearInterruptStatus(FR_DMA, 1u << 1);
  NVIC_ClearPendingIRQ(DMA0_INT_IRQn);
  NVIC_EnableIRQ(DMA0_INT_IRQn);
  dma_start(1, FR_DMA_UART_RX_TRIG, (uint32_t)&h->Instance->RDR, (uint32_t)d, 0, n);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Abort(UART_HandleTypeDef *h) {
  DL_UART_Main_disableInterrupt(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_TX | DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_EOT_DONE);
  DL_DMA_disableChannel(FR_DMA, 0); DL_DMA_disableChannel(FR_DMA, 1);
  h->gState = h->RxState = HAL_UART_STATE_READY; h->fr_dma_tx = h->fr_dma_rx = 0; h->ReceptionType = 0;
  return HAL_OK;
}
__weak void HAL_UART_MspInit(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_ErrorCallback(UART_HandleTypeDef *h) { (void)h; }

void UC12_IRQHandler(void) {
  UART_HandleTypeDef *h = g_uart[0];
  if (!h) { DL_UART_Main_clearInterruptStatus(UC12, 0xFFFFFFFFu); return; }
  UNICOMM_Inst_Regs *u = FR_DLUART(h->Instance);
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
      if (!h->RxXferCount) { DL_UART_Main_disableInterrupt(u, DL_UART_MAIN_INTERRUPT_RX); h->RxState = HAL_UART_STATE_READY; fr_uart_rx_done(h); }
      break;
    default: break;
  }
}

/* the examples' console trace: "<text> t=<n>\r\n" built by hand, because printf is large and ST's privilege examples run on a small process stack (and the console printf drops numbers) */
void fr_trace(const char *text, unsigned v) {
  char b[48]; char *o = b; while (*text && o < b + 30 && !(text[0] == ' ' && text[1] == 't' && text[2] == '=')) *o++ = *text++;   /* the text up to " t=": a caller's printf format is accepted and its tail ignored */
  *o++ = ' '; *o++ = 't'; *o++ = '='; char d[11]; int n = 0; do { d[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
  while (n) *o++ = d[--n];
  *o++ = '\r'; *o++ = '\n';
  if (g_uart[0]) HAL_UART_Transmit(g_uart[0], (const uint8_t *)b, (uint16_t)(o - b), 100);
}

/* ================= DMA: memory to memory on DMA0 channel 2 (channels 0 and 1 belong to the UART calls) ================= */
static DMA_HandleTypeDef *g_dma2;
HAL_StatusTypeDef HAL_DMA_Init(DMA_HandleTypeDef *h) { h->State = HAL_DMA_STATE_READY; h->ErrorCode = 0; return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_DeInit(DMA_HandleTypeDef *h) { h->State = HAL_DMA_STATE_RESET; return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_Start_IT(DMA_HandleTypeDef *h, uint32_t src, uint32_t dst, uint32_t len) {
  if (h->Init.Direction != DMA_MEMORY_TO_MEMORY) return HAL_ERROR;      /* peripheral requests go through the HAL_UART_*_DMA calls */
  uint32_t pw = h->Init.PeriphDataAlignment == DMA_PDATAALIGN_HALFWORD ? DL_DMA_WIDTH_HALF_WORD : h->Init.PeriphDataAlignment == DMA_PDATAALIGN_WORD ? DL_DMA_WIDTH_WORD : DL_DMA_WIDTH_BYTE;
  uint32_t mw = h->Init.MemDataAlignment == DMA_MDATAALIGN_HALFWORD ? DL_DMA_WIDTH_HALF_WORD : h->Init.MemDataAlignment == DMA_MDATAALIGN_WORD ? DL_DMA_WIDTH_WORD : DL_DMA_WIDTH_BYTE;
  DL_DMA_Config c = { .trigger = DMA0_SOFTWARE_TRIG, .triggerType = DL_DMA_TRIGGER_TYPE_EXTERNAL, .transferMode = DL_DMA_SINGLE_BLOCK_TRANSFER_MODE,
    .extendedMode = DL_DMA_NORMAL_MODE, .srcWidth = (DL_DMA_WIDTH)pw, .destWidth = (DL_DMA_WIDTH)mw,
    .srcIncrement = h->Init.PeriphInc == DMA_PINC_ENABLE ? DL_DMA_ADDR_INCREMENT : DL_DMA_ADDR_UNCHANGED, .destIncrement = h->Init.MemInc == DMA_MINC_ENABLE ? DL_DMA_ADDR_INCREMENT : DL_DMA_ADDR_UNCHANGED };
  g_dma2 = h; h->State = HAL_DMA_STATE_BUSY;
  DL_DMA_initChannel(FR_DMA, 2, &c);
  DL_DMA_setSrcAddr(FR_DMA, 2, src); DL_DMA_setDestAddr(FR_DMA, 2, dst); DL_DMA_setTransferSize(FR_DMA, 2, len);
  DL_DMA_clearInterruptStatus(FR_DMA, 1u << 2); DL_DMA_enableInterrupt(FR_DMA, 1u << 2); NVIC_EnableIRQ(DMA0_INT_IRQn);
  DL_DMA_enableChannel(FR_DMA, 2);
  DL_DMA_startTransfer(FR_DMA, 2);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_DMA_Start(DMA_HandleTypeDef *h, uint32_t src, uint32_t dst, uint32_t len) { return HAL_DMA_Start_IT(h, src, dst, len); }
HAL_StatusTypeDef HAL_DMA_Abort(DMA_HandleTypeDef *h) { DL_DMA_disableChannel(FR_DMA, 2); h->State = HAL_DMA_STATE_READY; return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_Abort_IT(DMA_HandleTypeDef *h) { HAL_DMA_Abort(h); if (h->XferAbortCallback) h->XferAbortCallback(h); return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_PollForTransfer(DMA_HandleTypeDef *h, uint32_t level, uint32_t to) {
  uint32_t t0 = uwTick; (void)level;
  while (h->State == HAL_DMA_STATE_BUSY) if (timed_out(t0, to)) return HAL_TIMEOUT;
  return HAL_OK;
}
void HAL_DMA_IRQHandler(DMA_HandleTypeDef *h) { (void)h; }
uint32_t HAL_DMA_GetError(DMA_HandleTypeDef *h) { return h->ErrorCode; }

/* ================= printf: TI's C library reaches the console through fputc and fputs ================= */
#include <stdio.h>
extern int __io_putchar(int ch) __attribute__((weak));
static void console_put(const char *p, unsigned n) {
  if (__io_putchar) { for (unsigned i = 0; i < n; i++) __io_putchar((unsigned char)p[i]); }
  else if (g_uart[0]) HAL_UART_Transmit(g_uart[0], (const uint8_t *)p, (uint16_t)n, 1000);
}
__weak int fputc(int c, FILE *f) { (void)f; char ch = (char)c; console_put(&ch, 1); return c; }
__weak int fputs(const char *s, FILE *f) { (void)f; console_put(s, (unsigned)strlen(s)); return 0; }

uint32_t fr_uart_idle_spin = 2000000u;   /* about 60 ms at 32 MHz: far longer than the last frame of a 9600 baud byte; a test sets it to 0 to see the error report */
#define FR_UART_IDLE_SPIN fr_uart_idle_spin
void DMA0_IRQHandler(void) {
  UART_HandleTypeDef *h = g_uart[0];
  switch (DL_DMA_getPendingInterrupt(FR_DMA)) {
    case DL_DMA_EVENT_IIDX_DMACH0:
      DL_UART_Main_disableDMATransmitEvent(UC12);
      DL_DMA_disableInterrupt(FR_DMA, DL_DMA_INTERRUPT_CHANNEL0);
      if (h) {
        uint32_t spin = 0; while (DL_UART_Main_isBusy(UC12) && spin < FR_UART_IDLE_SPIN) spin++;          /* bounded: a stalled line must not trap the CPU in this interrupt */
        int stuck = DL_UART_Main_isBusy(UC12);
        h->gState = HAL_UART_STATE_READY; h->fr_dma_tx = 0;
        if (stuck) { h->ErrorCode |= HAL_UART_ERROR_DMA; HAL_UART_ErrorCallback(h); } else HAL_UART_TxCpltCallback(h);
      }
      break;
    case DL_DMA_EVENT_IIDX_DMACH1:
      DL_UART_Main_disableDMAReceiveEvent(UC12, DL_UART_DMA_INTERRUPT_RX);
      DL_DMA_disableInterrupt(FR_DMA, DL_DMA_INTERRUPT_CHANNEL1);
      if (h) { h->RxState = HAL_UART_STATE_READY; h->fr_dma_rx = 0; fr_uart_rx_done(h); }
      break;
    case DL_DMA_EVENT_IIDX_DMACH2:
      DL_DMA_disableInterrupt(FR_DMA, DL_DMA_INTERRUPT_CHANNEL2);
      if (g_dma2) { g_dma2->State = HAL_DMA_STATE_READY; if (g_dma2->XferCpltCallback) g_dma2->XferCpltCallback(g_dma2); }
      break;
    default: break;
  }
}

/* ================= TIM: nine chip timers, one vector each ================= */
/* The chip's timers count down from LOAD to zero; ST's count up from zero to ARR. __HAL_TIM_GET_COUNTER returns period - CTR so it reads like ST's up-counter. */
static TIM_HandleTypeDef *g_tim[9];
static int tim_idx(TIM_TypeDef *t) {
  return t == TIMA0_0 ? 0 : t == TIMA0_1 ? 1 : t == TIMG4_0 ? 2 : t == TIMG4_1 ? 3 : t == TIMG4_2 ? 4 : t == TIMG4_3 ? 5 : t == TIMG8_0 ? 6 : t == TIMG8_1 ? 7 : t == TIMG12_0 ? 8 : -1;
}
static IRQn_Type tim_irq(TIM_TypeDef *t) {
  static const IRQn_Type irq[9] = { TIMA0_0_INT_IRQn, TIMA0_1_INT_IRQn, TIMG4_0_INT_IRQn, TIMG4_1_INT_IRQn, TIMG4_2_INT_IRQn, TIMG4_3_INT_IRQn, TIMG8_0_INT_IRQn, TIMG8_1_INT_IRQn, TIMG12_0_INT_IRQn };
  return irq[tim_idx(t)];
}
static void tim_clock(TIM_HandleTypeDef *h) {
  /* ST: counter clock = bus / (PSC + 1), PSC up to 65535. Here an 8-bit prescaler (1 to 256) times a divider (1 to 8): 2048 at most; the excess goes into the period. */
  uint32_t P1 = h->Init.Prescaler + 1u, div, d8 = 1u, num, den;
  h->fr_period = h->Init.Period;
  fr_clk_tim_scale(h->Instance, &num, &den);
  if (num != den) fr_clk_tim_counts(num, den, &P1, &h->fr_period, h->Init.Period);
  if (h->Instance == TIMG12_0) {                          /* the 32-bit timer has no prescaler (logs/mspm33c321a/timer-clock-domains-probe.log): ST's prescaler goes into the period, the divider (1 to 8) only if 32 bits are not enough */
    uint64_t total = (uint64_t)P1 * (h->fr_period + 1u); uint32_t dd = 1u;
    while (total / dd > 0xFFFFFFFFull && dd < 8u) dd++;
    h->fr_period = (uint32_t)(total / dd - 1u);
    DL_Timer_ClockConfig c32 = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = (DL_TIMER_CLOCK_DIVIDE)(dd - 1u), .prescale = 0 };
    DL_Timer_setClockConfig(h->Instance, &c32);
    return;
  }
  div = P1;
  if (div > 2048u) { uint64_t total = (uint64_t)div * (h->fr_period + 1u); h->fr_period = (uint32_t)(total / 2048u) - 1u; div = 2048u; P1 = 2048u; }
  while (div > 256u && d8 < 8u) { d8++; div = (P1 + d8 - 1u) / d8; }
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = (DL_TIMER_CLOCK_DIVIDE)(d8 - 1u), .prescale = (uint8_t)(div - 1u) };
  DL_Timer_setClockConfig(h->Instance, &cc);
}
static void tim_power(TIM_HandleTypeDef *h) {
  int i = tim_idx(h->Instance); if (i >= 0) g_tim[i] = h;
  DL_Timer_reset(h->Instance); DL_Timer_enablePower(h->Instance); delay_cycles(FR_PWREN_CYCLES);
}
__weak void HAL_TIM_Base_MspInit(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_PWM_MspInit(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_IC_MspInit(TIM_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_TIM_Base_Init(TIM_HandleTypeDef *h) {
  if (tim_idx(h->Instance) < 0) return HAL_ERROR;
  tim_power(h); HAL_TIM_Base_MspInit(h);
  tim_clock(h);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = h->fr_period, .startTimer = DL_TIMER_STOP };
  DL_Timer_initTimerMode(h->Instance, &tc);
  DL_Timer_enableClock(h->Instance);
  h->State = 1;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Base_DeInit(TIM_HandleTypeDef *h) { DL_Timer_stopCounter(h->Instance); DL_Timer_disableClock(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *h) { DL_Timer_startCounter(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *h) {
  DL_Timer_clearInterruptStatus(h->Instance, DL_TIMER_INTERRUPT_ZERO_EVENT);
  DL_Timer_enableInterrupt(h->Instance, DL_TIMER_INTERRUPT_ZERO_EVENT);
  NVIC_EnableIRQ(tim_irq(h->Instance));
  DL_Timer_startCounter(h->Instance); return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Base_Stop(TIM_HandleTypeDef *h) { DL_Timer_stopCounter(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef *h) { DL_Timer_disableInterrupt(h->Instance, DL_TIMER_INTERRUPT_ZERO_EVENT); DL_Timer_stopCounter(h->Instance); return HAL_OK; }
__weak void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_OC_DelayElapsedCallback(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_PWM_PulseFinishedCallback(TIM_HandleTypeDef *h) { (void)h; }
void HAL_TIM_IRQHandler(TIM_HandleTypeDef *h) { (void)h; }
static void tim_vector(TIM_TypeDef *t) {
  TIM_HandleTypeDef *h = g_tim[tim_idx(t)];
  uint32_t ch = 0;
  switch (DL_Timer_getPendingInterrupt(t)) {
    case DL_TIMER_IIDX_ZERO: if (h) HAL_TIM_PeriodElapsedCallback(h); return;
    case DL_TIMER_IIDX_CC0_DN: case DL_TIMER_IIDX_CC0_UP: ch = 1; break;
    case DL_TIMER_IIDX_CC1_DN: case DL_TIMER_IIDX_CC1_UP: ch = 2; break;
    case DL_TIMER_IIDX_CC2_DN: case DL_TIMER_IIDX_CC2_UP: ch = 4; break;
    case DL_TIMER_IIDX_CC3_DN: case DL_TIMER_IIDX_CC3_UP: ch = 8; break;
    default: return;
  }
  if (!h) return;
  h->Channel = (HAL_TIM_ActiveChannel)ch;
  if (h->fr_ic) HAL_TIM_IC_CaptureCallback(h); else HAL_TIM_PWM_PulseFinishedCallback(h);
  h->Channel = HAL_TIM_ACTIVE_CHANNEL_CLEARED;
}
void TIMA0_0_IRQHandler(void) { tim_vector(TIMA0_0); }
void TIMA0_1_IRQHandler(void) { tim_vector(TIMA0_1); }
void TIMG4_0_IRQHandler(void) { tim_vector(TIMG4_0); }
void TIMG4_1_IRQHandler(void) { tim_vector(TIMG4_1); }
void TIMG4_2_IRQHandler(void) { tim_vector(TIMG4_2); }
void TIMG4_3_IRQHandler(void) { tim_vector(TIMG4_3); }
void TIMG8_0_IRQHandler(void) { tim_vector(TIMG8_0); }
void TIMG8_1_IRQHandler(void) { tim_vector(TIMG8_1); }
void TIMG12_0_IRQHandler(void) { tim_vector(TIMG12_0); }
uint32_t fr_tim_get_counter(TIM_HandleTypeDef *h) { return fr_cnt_s(h->Init.Period, h->fr_period, h->fr_period - DL_Timer_getTimerCount(h->Instance)); }
void fr_tim_set_counter(TIM_HandleTypeDef *h, uint32_t v) { v = fr_cnt_c(h->Init.Period, h->fr_period, v); DL_Timer_setTimerCount(h->Instance, v >= h->fr_period ? 0u : h->fr_period - v); }
void fr_tim_set_autoreload(TIM_HandleTypeDef *h, uint32_t v) { h->Init.Period = v; tim_clock(h); DL_Timer_setLoadValue(h->Instance, h->fr_period); }
void fr_tim_set_prescaler(TIM_HandleTypeDef *h, uint32_t v) { h->Init.Prescaler = v; tim_clock(h); }
static uint32_t tim_mask(uint32_t it) {
  uint32_t m = 0;
  if (it & TIM_IT_UPDATE) m |= DL_TIMER_INTERRUPT_ZERO_EVENT;
  if (it & TIM_IT_CC1) m |= DL_TIMER_INTERRUPT_CC0_DN_EVENT | DL_TIMER_INTERRUPT_CC0_UP_EVENT;
  if (it & TIM_IT_CC2) m |= DL_TIMER_INTERRUPT_CC1_DN_EVENT | DL_TIMER_INTERRUPT_CC1_UP_EVENT;
  if (it & TIM_IT_CC3) m |= DL_TIMER_INTERRUPT_CC2_DN_EVENT | DL_TIMER_INTERRUPT_CC2_UP_EVENT;
  if (it & TIM_IT_CC4) m |= DL_TIMER_INTERRUPT_CC3_DN_EVENT | DL_TIMER_INTERRUPT_CC3_UP_EVENT;
  return m;
}
void fr_tim_enable_it(TIM_HandleTypeDef *h, uint32_t it, int on) {
  uint32_t m = tim_mask(it);
  if (on) { DL_Timer_enableInterrupt(h->Instance, m); NVIC_EnableIRQ(tim_irq(h->Instance)); } else DL_Timer_disableInterrupt(h->Instance, m);
}
uint32_t fr_tim_get_flag(TIM_HandleTypeDef *h, uint32_t f) { return DL_Timer_getRawInterruptStatus(h->Instance, tim_mask(f)) ? 1u : 0u; }
void fr_tim_clear_flag(TIM_HandleTypeDef *h, uint32_t f) { DL_Timer_clearInterruptStatus(h->Instance, tim_mask(f)); }

/* The interrupt bit of ST channel ch (TIM_CHANNEL_1 to _4); 0 for a value that is not a channel and for a channel the chip timer lacks (TIMA0_0 and TIMA0_1 have four compare channels, the others two). */
static uint32_t tim_ch_it(TIM_HandleTypeDef *h, uint32_t ch) { uint32_t n = ch >> 2; return (ch & 3u) == 0u && n < ((h->Instance == TIMA0_0 || h->Instance == TIMA0_1) ? 4u : 2u) ? (TIM_IT_CC1 << n) : 0u; }

/* PWM: edge-aligned, down-counting; the output is high while the counter is above the compare value. Pins are not routed (a BoosterPack may be stacked). */
HAL_StatusTypeDef HAL_TIM_PWM_Init(TIM_HandleTypeDef *h) {
  if (tim_idx(h->Instance) < 0) return HAL_ERROR;
  tim_power(h); HAL_TIM_PWM_MspInit(h);
  tim_clock(h);
  DL_Timer_PWMConfig pc = { .period = h->fr_period, .pwmMode = DL_TIMER_PWM_MODE_EDGE_ALIGN, .isTimerWithFourCC = (h->Instance == TIMA0_0 || h->Instance == TIMA0_1), .startTimer = DL_TIMER_STOP };
  DL_Timer_initPWMMode(h->Instance, &pc);
  h->fr_pwm = 1;
  DL_Timer_enableClock(h->Instance);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_PWM_DeInit(TIM_HandleTypeDef *h) { return HAL_TIM_Base_DeInit(h); }
HAL_StatusTypeDef HAL_TIM_OC_Init(TIM_HandleTypeDef *h) { return HAL_TIM_PWM_Init(h); }
HAL_StatusTypeDef HAL_TIM_PWM_ConfigChannel(TIM_HandleTypeDef *h, TIM_OC_InitTypeDef *oc, uint32_t ch) {
  uint32_t idx = ch >> 2;
  if (idx == 0) DL_Timer_setCounterControl(h->Instance, DL_TIMER_CZC_CCCTL0_ZCOND, DL_TIMER_CAC_CCCTL0_ACOND, DL_TIMER_CLC_CCCTL0_LCOND);
  DL_Timer_setCaptureCompareOutCtl(h->Instance, DL_TIMER_CC_OCTL_INIT_VAL_LOW,
      oc->OCPolarity ? DL_TIMER_CC_OCTL_INV_OUT_ENABLED : DL_TIMER_CC_OCTL_INV_OUT_DISABLED, DL_TIMER_CC_OCTL_SRC_FUNCVAL, idx);
  DL_Timer_setCaptCompUpdateMethod(h->Instance, DL_TIMER_CC_UPDATE_METHOD_IMMEDIATE, idx);
  fr_tim_set_compare(h, ch, oc->Pulse);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_OC_ConfigChannel(TIM_HandleTypeDef *h, TIM_OC_InitTypeDef *oc, uint32_t ch) { return HAL_TIM_PWM_ConfigChannel(h, oc, ch); }
void fr_tim_set_compare(TIM_HandleTypeDef *h, uint32_t ch, uint32_t pulse) {
  pulse = fr_cnt_c(h->Init.Period, h->fr_period, pulse);
  uint32_t cc = pulse >= h->fr_period ? 0u : h->fr_period - pulse;
  DL_Timer_setCaptureCompareValue(h->Instance, cc, (DL_TIMER_CC_INDEX)(ch >> 2));
}
uint32_t fr_tim_get_compare(TIM_HandleTypeDef *h, uint32_t ch) {
  uint32_t cc = DL_Timer_getCaptureCompareValue(h->Instance, (DL_TIMER_CC_INDEX)(ch >> 2));
  return fr_cnt_s(h->Init.Period, h->fr_period, h->fr_period - cc);
}
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *h, uint32_t ch) { (void)ch; DL_Timer_startCounter(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_PWM_Start_IT(TIM_HandleTypeDef *h, uint32_t ch) { uint32_t it = tim_ch_it(h, ch); if (!it) return HAL_ERROR; fr_tim_enable_it(h, it, 1); return HAL_TIM_PWM_Start(h, ch); }
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *h, uint32_t ch) { (void)ch; DL_Timer_stopCounter(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_PWM_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch) { uint32_t it = tim_ch_it(h, ch); if (!it) return HAL_ERROR; fr_tim_enable_it(h, it, 0); return HAL_TIM_PWM_Stop(h, ch); }
HAL_StatusTypeDef HAL_TIM_OC_Start_IT(TIM_HandleTypeDef *h, uint32_t ch) { return HAL_TIM_PWM_Start_IT(h, ch); }
HAL_StatusTypeDef HAL_TIM_OC_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch) { return HAL_TIM_PWM_Stop_IT(h, ch); }
HAL_StatusTypeDef HAL_TIM_IC_Init(TIM_HandleTypeDef *h) {
  if (tim_idx(h->Instance) < 0) return HAL_ERROR;
  tim_power(h); HAL_TIM_IC_MspInit(h);
  tim_clock(h);
  DL_Timer_CaptureConfig cc = { .captureMode = DL_TIMER_CAPTURE_MODE_EDGE_TIME, .period = h->fr_period, .startTimer = DL_TIMER_STOP,
                                .edgeCaptMode = DL_TIMER_CAPTURE_EDGE_DETECTION_MODE_RISING, .inputChan = DL_TIMER_INPUT_CHAN_0, .inputInvMode = DL_TIMER_CC_INPUT_INV_NOINVERT };
  DL_Timer_initCaptureMode(h->Instance, &cc);
  h->fr_ic = 1;
  DL_Timer_enableClock(h->Instance);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_IC_ConfigChannel(TIM_HandleTypeDef *h, TIM_IC_InitTypeDef *ic, uint32_t ch) {
  if (!tim_ch_it(h, ch)) return HAL_ERROR;                   /* a channel this chip timer does not have */
  uint32_t idx = ch >> 2;
  DL_Timer_setCaptureCompareInput(h->Instance, ic->ICPolarity == TIM_ICPOLARITY_FALLING ? DL_TIMER_CC_INPUT_INV_INVERT : DL_TIMER_CC_INPUT_INV_NOINVERT, DL_TIMER_CC_IN_SEL_CCPX, (DL_TIMER_CC_INDEX)idx);
  if (idx != 0u) DL_Timer_setCaptureCompareCtl(h->Instance, DL_TIMER_CC_MODE_CAPTURE, DL_TIMER_CC_ZCOND_NONE | DL_TIMER_CC_ACOND_TIMCLK | DL_TIMER_CC_LCOND_NONE | DL_TIMER_CAPTURE_EDGE_DETECTION_MODE_RISING, (DL_TIMER_CC_INDEX)idx);   /* IC_Init set channel 0 up as the capture; another channel gets the same edge-time capture */
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_IC_Start(TIM_HandleTypeDef *h, uint32_t ch) { (void)ch; DL_Timer_startCounter(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *h, uint32_t ch) { uint32_t it = tim_ch_it(h, ch); if (!it) return HAL_ERROR; fr_tim_enable_it(h, it, 1); return HAL_TIM_IC_Start(h, ch); }
HAL_StatusTypeDef HAL_TIM_IC_Stop(TIM_HandleTypeDef *h, uint32_t ch) { (void)ch; DL_Timer_stopCounter(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_IC_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch) { uint32_t it = tim_ch_it(h, ch); if (!it) return HAL_ERROR; fr_tim_enable_it(h, it, 0); return HAL_TIM_IC_Stop(h, ch); }
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *h, uint32_t ch) { if (!tim_ch_it(h, ch)) return 0u; return fr_cnt_s(h->Init.Period, h->fr_period, h->fr_period - DL_Timer_getCaptureCompareValue(h->Instance, (DL_TIMER_CC_INDEX)(ch >> 2))); }

/* ================= not mapped yet on the MSPM33: HAL_ERROR (builds only) ================= */
HAL_StatusTypeDef HAL_FLASH_Unlock(void) { return HAL_OK; }
HAL_StatusTypeDef HAL_FLASH_Lock(void) { return HAL_OK; }
uint32_t HAL_FLASH_GetError(void) { return 1u; }
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *pageError) { (void)e; (void)pageError; return HAL_ERROR; }
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t addr, uint64_t data) { (void)type; (void)addr; (void)data; return HAL_ERROR; }
HAL_StatusTypeDef HAL_IWDG_Init(IWDG_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_IWDG_Refresh(IWDG_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
/* ================= ADC: the HSADC block (ADC0), polled, software trigger, 12 bits =================
   ST's ADC_CHANNEL_0 to 3 are chip inputs 0 to 3 (PA27, PA26, PA25, PA24: header pins; PA25 and PA24 are not used by the Education BoosterPack). One conversion per rank (1 to 16),
   run in rank order by one software trigger of sequencer 1; the result of rank n is read in order by HAL_ADC_GetValue. The reference is the chip's internal 2.5 V (VREF): the
   chip's default reference is the external VREF+ pin and nothing is wired to it. A pad pull (FR_ADC_BENCH_PULL_UP or _DOWN) holds a floating input at a rail, as on the LP-MSPM0G5187.
   Not mapped (return HAL_ERROR): interrupt and DMA starts, continuous mode, resolutions other than 12 bits, the temperature sensor, the analog watchdog. */
#ifdef FR_ADC_BENCH_PULL_UP
#define FR_ADC_PULL DL_GPIO_RESISTOR_PULL_UP
#else
#define FR_ADC_PULL DL_GPIO_RESISTOR_PULL_DOWN
#endif
#define FR_ADC_WINDOW 64u                      /* sample window in ADC clocks (32 MHz): 2 us */
#define FR_ADC_SPIN 200000u
static uint8_t g_adc_chan[16];
static int adc_pin(uint32_t ch) { return ch == 0 ? 27 : ch == 1 ? 26 : ch == 2 ? 25 : ch == 3 ? 24 : -1; }
__weak void HAL_ADC_MspInit(ADC_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *h) {
  if (!h || h->Instance != ADC1) return HAL_ERROR;                                  /* the ADC0 block only; ADC2 is not routed */
  if (h->Init.ContinuousConvMode == ENABLE || (h->Init.Resolution != 0 && h->Init.Resolution != ADC_RESOLUTION_12B)) return HAL_ERROR;
  HAL_ADC_MspInit(h);
  DL_HSADC_reset(ADC0_ADC_LITE_REGS); DL_VREF_reset(VREF);
  DL_HSADC_enablePower(ADC0_ADC_LITE_REGS); DL_VREF_enablePower(VREF); delay_cycles(64);
  DL_HSADC_setClockDivideRatio(ADC0_ADC_LITE_REGS, DL_HSADC_CLOCK_DIVIDE_1_0);
  static const DL_VREF_Config vc = { .vrefEnable = DL_VREF_ENABLE_ENABLE, .bufConfig = DL_VREF_BUFCONFIG_OUTPUT_2_5V, .shModeEnable = DL_VREF_SHMODE_DISABLE, .holdCycleCount = DL_VREF_HOLD_MIN, .shCycleCount = DL_VREF_SH_MIN };
  DL_VREF_configReference(VREF, &vc);
  uint32_t i; for (i = 0; i < FR_ADC_SPIN && DL_VREF_getStatus(VREF) == DL_VREF_CTL1_READY_NOTRDY; i++) { }
  if (i == FR_ADC_SPIN) { h->ErrorCode = HAL_ADC_ERROR_INTERNAL; h->State = HAL_ADC_STATE_ERROR_INTERNAL; return HAL_ERROR; }   /* the reference never settled */
  DL_HSADC_PowerUp(ADC0_ADC_LITE_REGS);
  delay_cycles(FR_CPUCLK_HZ / 500u);                                                /* 2 ms for the converter to power up */
  h->fr_n = 0; h->fr_next = 0; h->ErrorCode = 0; h->State = HAL_ADC_STATE_READY;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_DeInit(ADC_HandleTypeDef *h) {
  if (!h || h->Instance != ADC1) return HAL_ERROR;
  DL_HSADC_PowerDown(ADC0_ADC_LITE_REGS); DL_VREF_disableInternalRef(VREF);
  DL_HSADC_disablePower(ADC0_ADC_LITE_REGS); h->State = HAL_ADC_STATE_RESET; return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c) {
  if (!h || !c || h->State != HAL_ADC_STATE_READY) return HAL_ERROR;
  if (c->Rank == ADC_RANK_NONE) return HAL_OK;
  int pin = adc_pin(c->Channel);
  if (pin < 0) return HAL_ERROR;                                                    /* the temperature sensor, VREFINT, VBAT and the rest have no input here */
  uint32_t idx = h->fr_n;                                                           /* rank order is the order of the calls: ST's Rank numbers count from 1 in the same order */
  if (c->Rank >= 1 && c->Rank <= 16) idx = c->Rank - 1u;
  if (idx > 15u) return HAL_ERROR;                                                  /* the block has 16 conversion slots */
  uint32_t pincm = (uint32_t)(FR_PINCM_A[pin] - 1);
  DL_GPIO_initPeripheralAnalogFunction(pincm);
#if defined(FR_ADC_BENCH_PULL_UP) || defined(FR_ADC_BENCH_PULL_DOWN)
  DL_GPIO_initDigitalInputFeatures(pincm, DL_GPIO_INVERSION_DISABLE, FR_ADC_PULL, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
#endif
  g_adc_chan[idx] = (uint8_t)c->Channel;
  DL_HSADC_SOCChannelSelect(ADC0_ADC_LITE_REGS, (DL_HSADC_SOC_NUMBER)idx, (DL_HSADC_ADCIN)c->Channel);
  if (idx + 1u > h->fr_n) h->fr_n = (uint8_t)(idx + 1u);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h) {
  if (!h || h->State != HAL_ADC_STATE_READY || h->fr_n == 0) return HAL_ERROR;     /* no channel configured: nothing to convert */
  DL_HSADC_SOC_NUMBER last = (DL_HSADC_SOC_NUMBER)(h->fr_n - 1u);
  DL_HSADC_setupSequencer(ADC0_ADC_LITE_REGS, DL_HSADC_SEQ_NUMBER1, FR_ADC_WINDOW, DL_HSADC_TRIGGER_TIELOW_SW, DL_HSADC_SOC_NUMBER0);
  DL_HSADC_setEndOfSequencer(ADC0_ADC_LITE_REGS, last);
  DL_HSADC_enableSequencer(ADC0_ADC_LITE_REGS, DL_HSADC_SEQ_NUMBER1);
  DL_HSADC_InterruptStatusClear(ADC0_ADC_LITE_REGS, DL_HSADC_INT_1);
  DL_HSADC_InterruptSourceSelect(ADC0_ADC_LITE_REGS, DL_HSADC_INT_1, last);
  DL_HSADC_enableInterrupt(ADC0_ADC_LITE_REGS, DL_HSADC_INT_1);                     /* the raw flag is what PollForConversion reads; the NVIC line stays off */
  h->fr_next = 0;
  DL_HSADC_triggerSequencerSoftwareForce(ADC0_ADC_LITE_REGS, DL_HSADC_SEQ_NUMBER1);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t to) {
  if (!h) return HAL_ERROR;
  uint32_t t0 = uwTick;
  while (!DL_HSADC_getRawInterruptStatus(ADC0_ADC_LITE_REGS, DL_HSADC_INT_1)) if (timed_out(t0, to)) return HAL_TIMEOUT;
  return HAL_OK;
}
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h) {
  if (!h || h->fr_next >= h->fr_n) return 0;
  return DL_HSADC_getResult(ADC0_ADC_LITE_RESULT_REGS, (DL_HSADC_SOC_NUMBER)h->fr_next++) & 0xFFFu;
}
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *h) { if (!h) return HAL_ERROR; DL_HSADC_disableSequencer(ADC0_ADC_LITE_REGS, DL_HSADC_SEQ_NUMBER1); return HAL_OK; }
HAL_StatusTypeDef HAL_ADC_Start_IT(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_Start_DMA(ADC_HandleTypeDef *h, uint32_t *buf, uint32_t n) { (void)h; (void)buf; (void)n; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_Stop_IT(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADC_Stop_DMA(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
__weak void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *h) { (void)h; }
void HAL_ADC_IRQHandler(ADC_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_I2C_DeInit(I2C_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t t) { (void)h; (void)a; (void)d; (void)n; (void)t; return HAL_ERROR; }
HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t t) { (void)h; (void)a; (void)d; (void)n; (void)t; return HAL_ERROR; }
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t ms, uint8_t *d, uint16_t n, uint32_t t) { (void)h; (void)a; (void)m; (void)ms; (void)d; (void)n; (void)t; return HAL_ERROR; }
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t ms, uint8_t *d, uint16_t n, uint32_t t) { (void)h; (void)a; (void)m; (void)ms; (void)d; (void)n; (void)t; return HAL_ERROR; }
HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *h, uint16_t a, uint32_t tr, uint32_t t) { (void)h; (void)a; (void)tr; (void)t; return HAL_ERROR; }
__weak void HAL_I2C_MspInit(I2C_HandleTypeDef *h) { (void)h; }
/* ================= SPI: controller on UC2, blocking; the _IT and _DMA forms run to their end inside the call ================= */
/* ST's SPI1 to SPI4 are UC2 (PB18 SCLK, PB17 PICO, PB19 POCI; chip select stays a GPIO), 8-bit frames, controller only. -DFR_SPI_INTERNAL_LOOPBACK joins the block's output to its input inside
   the chip and leaves the pins alone, so a program sees its own bytes with nothing wired. A clock change after HAL_SPI_Init does not re-derive the bit rate (the MSPM0 path does). */
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef *h) {
  if (!h || h->Instance != SPI1) return HAL_ERROR;
  if (h->Init.Mode != SPI_MODE_MASTER || (h->Init.DataSize != SPI_DATASIZE_8BIT && h->Init.DataSize != 0u)) return HAL_ERROR;   /* a controller with 8-bit frames only */
  HAL_SPI_MspInit(h);
  DL_SPI_reset(UC2); DL_SPI_enablePower(UC2); delay_cycles(FR_PWREN_CYCLES);
#ifndef FR_SPI_INTERNAL_LOOPBACK
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM44, IOMUX_PINCM44_PF_UC2_SCLK);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM43, IOMUX_PINCM43_PF_UC2_PICO);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM45, IOMUX_PINCM45_PF_UC2_POCI);
#endif
  static DL_SPI_ClockConfig cc = { .clockSel = DL_SPI_CLOCK_BUSCLK, .divideRatio = DL_SPI_CLOCK_DIVIDE_RATIO_1 };
  DL_SPI_setClockConfig(UC2, &cc);
  DL_SPI_Config c = { .mode = DL_SPI_MODE_CONTROLLER, .frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL0_PHA0, .parity = DL_SPI_PARITY_NONE,
                      .dataSize = DL_SPI_DATA_SIZE_8, .bitOrder = h->Init.FirstBit ? DL_SPI_BIT_ORDER_LSB_FIRST : DL_SPI_BIT_ORDER_MSB_FIRST, .chipSelectPin = DL_SPI_CHIP_SELECT_0 };
  if (h->Init.CLKPolarity == 0 && h->Init.CLKPhase == 1) c.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL0_PHA1;
  if (h->Init.CLKPolarity == 1 && h->Init.CLKPhase == 0) c.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL1_PHA0;
  if (h->Init.CLKPolarity == 1 && h->Init.CLKPhase == 1) c.frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL1_PHA1;
  DL_SPI_init(UC2, &c);
  DL_SPI_setBitRateSerialClockDivider(UC2, fr_clk_spi_scr(h->Init.BaudRatePrescaler));    /* f = bus clock / (2 * (SCR + 1)) */
#ifdef FR_SPI_INTERNAL_LOOPBACK
  DL_SPI_enableLoopbackMode(UC2);
#endif
  DL_SPI_enable(UC2);
  h->ErrorCode = 0; h->State = HAL_SPI_STATE_READY;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_SPI_DeInit(SPI_HandleTypeDef *h) { if (!h || h->Instance != SPI1) return HAL_ERROR; DL_SPI_disable(UC2); h->State = 0; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n, uint32_t to) {
  if (!h || h->Instance != SPI1 || h->State != HAL_SPI_STATE_READY || n == 0 || (!tx && !rx)) return HAL_ERROR;
  h->State = HAL_SPI_STATE_BUSY;
  uint32_t t0 = uwTick;
  while (!DL_SPI_isRXFIFOEmpty(UC2)) (void)DL_SPI_receiveData8(UC2);              /* a byte left from an earlier call is not this call's answer */
  for (uint16_t k = 0; k < n; k++) {
    DL_SPI_transmitData8(UC2, tx ? tx[k] : 0xFFu);
    while (DL_SPI_isRXFIFOEmpty(UC2)) if (timed_out(t0, to)) { h->ErrorCode = 1u; h->State = HAL_SPI_STATE_READY; return HAL_TIMEOUT; }
    uint8_t b = DL_SPI_receiveData8(UC2); if (rx) rx[k] = b;
  }
  while (DL_SPI_isBusy(UC2)) if (timed_out(t0, to)) { h->ErrorCode = 1u; h->State = HAL_SPI_STATE_READY; return HAL_TIMEOUT; }
  h->State = HAL_SPI_STATE_READY;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) { if (!d) return HAL_ERROR; return HAL_SPI_TransmitReceive(h, d, 0, n, to); }
HAL_StatusTypeDef HAL_SPI_Receive(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) { if (!d) return HAL_ERROR; return HAL_SPI_TransmitReceive(h, 0, d, n, to); }
__weak void HAL_SPI_MspInit(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_RxCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_TxHalfCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *h) { (void)h; }
void HAL_SPI_IRQHandler(SPI_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_SPI_DMAPause(SPI_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_DMAResume(SPI_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_DMAStop(SPI_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_Abort(SPI_HandleTypeDef *h) { (void)h; return HAL_OK; }
#define SPI_ASYNC(NAME, CALL, CB) HAL_StatusTypeDef NAME { HAL_StatusTypeDef s = CALL; if (s == HAL_OK) CB(h); else HAL_SPI_ErrorCallback(h); return s; }
SPI_ASYNC(HAL_SPI_Transmit_IT(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n), HAL_SPI_Transmit(h, d, n, 1000), HAL_SPI_TxCpltCallback)
SPI_ASYNC(HAL_SPI_Receive_IT(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n), HAL_SPI_Receive(h, d, n, 1000), HAL_SPI_RxCpltCallback)
SPI_ASYNC(HAL_SPI_TransmitReceive_IT(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n), HAL_SPI_TransmitReceive(h, tx, rx, n, 1000), HAL_SPI_TxRxCpltCallback)
SPI_ASYNC(HAL_SPI_Transmit_DMA(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n), HAL_SPI_Transmit(h, d, n, 1000), HAL_SPI_TxCpltCallback)
SPI_ASYNC(HAL_SPI_Receive_DMA(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n), HAL_SPI_Receive(h, d, n, 1000), HAL_SPI_RxCpltCallback)
SPI_ASYNC(HAL_SPI_TransmitReceive_DMA(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n), HAL_SPI_TransmitReceive(h, tx, rx, n, 1000), HAL_SPI_TxRxCpltCallback)

#include "stm32_hal_mpu_mspm33.inc"    /* HAL_MPU_* on the ARMv8-M MPU, HAL_DMA_RegisterCallback */
#include "stm32_hal_cryp_mspm33.inc"   /* HAL_CRYP on the AES engine, HAL_RNG on the TRNG, HAL_HASH in software */
#include "stm32_hal_rcc_notify.inc"   /* re-derive baud and timer clocks after a clock switch */

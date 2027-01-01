/* STM32 HAL on MSPM0 DriverLib: implementation for the LP-MSPM0G3507. See stm32_hal_mspm0.h. */
#include "stm32_hal_mspm0.h"
#pragma clang diagnostic warning "-Wincompatible-pointer-types"   /* ST's instance structures (stm32_hal_regs.h) lie over the chip's register blocks: DriverLib takes the block's own pointer type */
#ifdef __MSPM33C321A__
#include "stm32_hal_mspm33.inc"   /* the Cortex-M33 chip: its own body, below the generic parts */
#else
#ifdef FR_TRACE_ADC
#include <stdio.h>
#endif
#ifdef __MSPM0G5187__
#include "boards/mspm0g5187/fr_pincm.h"
#elif defined(__MSPM0G3519__)
#include "boards/mspm0g3519/fr_pincm.h"       /* PB28 to PB31 exist only in this table; the G3507 table would map them to nothing */
#elif defined(__MSPM0L2228__)
#include "boards/mspm0l2228/fr_pincm.h"
#elif defined(FR_BOARD_L1306)
#include "boards/mspm0l1306/fr_pincm.h"
#elif defined(FR_BOARD_C1104)
#include "boards/mspm0c1104/fr_pincm.h"
#else
#include "fr_pincm_g3507.h"
#endif

volatile uint32_t uwTick;
#ifdef FR_PB_SCRIPT
void fr_pb_script_tick(uint32_t t);      /* stm32_ll_mspm0.c: the scripted button press for programs that wait on its interrupt */
__weak void HAL_IncTick(void) { uwTick += uwTickFreq; fr_rtc_poll(); fr_pb_script_tick(uwTick); }
#else
#if defined(FR_SMALL) && !defined(FR_WANT_RTC)
__weak void HAL_IncTick(void) { uwTick += uwTickFreq; }          /* the RTC alarm poll (492 bytes and the calendar's RAM) stays out unless the program calls HAL_RTC_* (build.sh scan) */
#else
__weak void HAL_IncTick(void) { uwTick += uwTickFreq; fr_rtc_poll(); }
#endif
#endif
__weak uint32_t HAL_GetTick(void) { return uwTick; }
__attribute__((weak)) void SysTick_Handler(void) { HAL_IncTick(); }
__weak void HAL_Delay(uint32_t ms) { uint32_t t0 = HAL_GetTick(), w = ms; if (w < HAL_MAX_DELAY) w += uwTickFreq; while ((uint32_t)(HAL_GetTick() - t0) < w) { } }   /* ST's: one tick more than asked, and HAL_MAX_DELAY stays the longest wait (ms + 1 wrapped to 0) */
void HAL_NVIC_SetPriority(IRQn_Type irq, uint32_t p, uint32_t s) { (void)s; NVIC_SetPriority(irq, p > 3 ? 3 : p); }
__attribute__((weak)) void Error_Handler(void) { __disable_irq(); for (;;) { } }

static uint32_t timed_out(uint32_t t0, uint32_t timeout) {
  return timeout != HAL_MAX_DELAY && ((uint32_t)(uwTick - t0) > timeout);
}

HAL_StatusTypeDef HAL_Init(void) {
  fr_clk_init();                                             /* the clock the chip came up with (SysConfig's), read from its registers */
  DL_GPIO_reset(GPIOA);
  DL_GPIO_enablePower(GPIOA);
#ifndef FR_SMALL                       /* the small chips have no port B */
  DL_GPIO_reset(GPIOB); DL_GPIO_enablePower(GPIOB);
#endif
#ifdef FR_PORT_C
  DL_GPIO_reset((GPIO_Regs *)GPIOC_BASE); DL_GPIO_enablePower((GPIO_Regs *)GPIOC_BASE);
#endif
  delay_cycles(16);
#ifdef FR_STARTUP_DELAY_MS            /* -DFR_STARTUP_DELAY_MS=3000: nothing sleeps for the first seconds, so the debugger can always get in (small boards, sleep examples) */
  delay_cycles(FR_CPUCLK_HZ / 1000u * FR_STARTUP_DELAY_MS);
#endif
  if (HAL_InitTick(3u) != HAL_OK) return HAL_ERROR;          /* ST's own call: a program that defines HAL_InitTick (a timer as the time base) replaces SysTick here; with no tick every timeout would hang */
  HAL_MspInit();
  return HAL_OK;
}

/* ================= GPIO and EXTI ================= */
#if defined(FR_ST_PINMAP) && defined(__MSPM0G3519__)
#define FR_PORT_C 1   /* the LP-MSPM0G3519 has a port C (GPIOC_BASE); only a program built with a pin map (frl port) is sent there, so the other images stay as they were */
#endif
#ifdef FR_PORT_C
static int pincm_of(GPIO_TypeDef *port, int pin) { if (!port) return -1; return (port == GPIOA ? FR_PINCM_A[pin] : port == GPIOB ? FR_PINCM_B[pin] : FR_PINCM_C[pin]) - 1; }
#else
static int pincm_of(GPIO_TypeDef *port, int pin) { if (!port) return -1; return (port == GPIOA ? FR_PINCM_A[pin] : FR_PINCM_B[pin]) - 1; }
#endif
void fr_nvic_enable(int irq) { if (irq >= 0) NVIC_EnableIRQ((IRQn_Type)irq); }
void fr_nvic_disable(int irq) { if (irq >= 0) NVIC_DisableIRQ((IRQn_Type)irq); }

void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *in) {
  if (fr_st_init_split(port, in)) return;   /* FR_ST_PINMAP: ST pins moved to the TI pins ioc2ti.py chose */
  if (!port) return;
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
      case GPIO_MODE_AF_PP:
      case GPIO_MODE_AF_OD:                                  /* alternate function: the peripheral's Init routes its own pins, so this is accepted with no effect */
        break;
      default:                                               /* input and the three IT modes */
        DL_GPIO_initDigitalInputFeatures(pc, DL_GPIO_INVERSION_DISABLE, res, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
        DL_GPIO_disableOutput(port, m);   /* every input and EXTI/EVT mode turns the output driver off, as on ST: the input features rewrite PINCM only, so a pin that was an output kept driving its pad */
        break;
    }
#if !defined(FR_SMALL) || defined(FR_WANT_GPIO_IRQ)
    if (in->Mode & 0x10000000u) {                            /* EXTI: edge select, then arm */
      uint32_t edge = (in->Mode >> 20) & 3u;                 /* 1 rising, 2 falling, 3 both */
      volatile uint32_t *pol = pin < 16 ? &port->POLARITY15_0 : &port->POLARITY31_16;
      int sh = (pin & 15) * 2;
      *pol = (*pol & ~(3u << sh)) | (edge << sh);
      if (!DL_GPIO_getEnabledInterrupts(port, m)) DL_GPIO_clearInterruptStatus(port, m);   /* a pin not yet armed drops the edge its own pad change made; an armed pin keeps its edge, so a second Init that changes the pull (the pad moves) still raises the interrupt, as on ST where the pending flag survives a re-init */
      DL_GPIO_enableInterrupt(port, m);
    }
#endif
  }
}
void HAL_GPIO_DeInit(GPIO_TypeDef *port, uint32_t pin) {
  if (!port) return;
  DL_GPIO_disableInterrupt(port, pin); DL_GPIO_disableOutput(port, pin);
  for (int i = 0; i < 32; i++) if ((pin >> i) & 1u) { int pc = pincm_of(port, i); if (pc >= 0) IOMUX->SECCFG.PINCM[pc] = 0; }
}
#ifdef FR_ST_PINMAP
#define FR_ST_MULTI(m) ((m) & ((m) - 1u))       /* ST writes several pins in one call (PIN_0 | PIN_1); the pin map moves them one at a time, each to its own TI pin */
#else
#define FR_ST_MULTI(m) 0u
#endif
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint32_t pin, GPIO_PinState s) {
  if (FR_ST_MULTI(pin)) { for (int i = 0; i < 32; i++) if ((pin >> i) & 1u) HAL_GPIO_WritePin(p, 1u << i, s); return; }
  fr_st_remap1(&p, &pin);
  if (!p) return;
  if (s) DL_GPIO_setPins(p, pin); else DL_GPIO_clearPins(p, pin);
}
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *p, uint32_t pin) {
  if (FR_ST_MULTI(pin)) { GPIO_PinState r = GPIO_PIN_RESET; for (int i = 0; i < 32; i++) if (((pin >> i) & 1u) && HAL_GPIO_ReadPin(p, 1u << i)) r = GPIO_PIN_SET; return r; }
  fr_st_remap1(&p, &pin); if (!p) return GPIO_PIN_RESET; return DL_GPIO_readPins(p, pin) ? GPIO_PIN_SET : GPIO_PIN_RESET; }
void HAL_GPIO_TogglePin(GPIO_TypeDef *p, uint32_t pin) {
  if (FR_ST_MULTI(pin)) { for (int i = 0; i < 32; i++) if ((pin >> i) & 1u) HAL_GPIO_TogglePin(p, 1u << i); return; }
  fr_st_remap1(&p, &pin); if (p) DL_GPIO_togglePins(p, pin); }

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

#ifdef __MSPM0G5187__
#define FR_DMA_UART_TX_TRIG DMA_UC0_TX_BD_TRIG
#define FR_DMA_UART_RX_TRIG DMA_UC0_RX_BD_TRIG
#else
#define FR_DMA_UART_TX_TRIG DMA_UART0_TX_TRIG
#define FR_DMA_UART_RX_TRIG DMA_UART0_RX_TRIG
#endif
/* ================= UART ================= */
#if (defined(FR_ST_ROUTES) && (defined(__MSPM33C321A__) || defined(FR_SMALL))) || ((defined(FR_ST_TIM_ROUTES) || defined(FR_ST_ADC_ROUTES)) && (defined(__MSPM0G5187__) || defined(__MSPM33C321A__) || defined(FR_SMALL)))
#error "FR_ST_ROUTES: the pin intake routes UART, I2C and SPI on the plain-block chips and the LP-MSPM0G5187 (UNICOMM blocks), timers and ADC channels on the plain-block chips only (cubemx/ioc2ti.py ROUTED_BOARDS, TIM_ADC_ROUTED)"
#endif
#ifdef FR_ST_ROUTES
static UART_HandleTypeDef *g_uart[8];              /* one slot per routed ST UART */
#else
static UART_HandleTypeDef *g_uart[1];              /* the backchannel UART (RAM is counted in bytes on the LP-MSPM0C1104) */
#endif
static UART_HandleTypeDef *g_console;              /* printf with no retarget goes here: the UART on the probe's serial pins, or the first one opened */
static UART_HandleTypeDef *g_dma_tx, *g_dma_rx;    /* the handle that owns DMA channel 0 (UART TX) and channel 1 (UART RX) */
#ifdef FR_ST_ROUTES
/* A project built from its CubeMX file (frl port): each ST instance is its own chip UART, and slot n is route n of st_pinmap.h. */
static int uart_idx(USART_TypeDef *u) { for (int k = 0; k < 8 && fr_st_uart_routes[k].base; k++) if (fr_st_uart_routes[k].base == (uint32_t)(uintptr_t)u) return k; return -1; }
#define uart_irqn(h)    ((IRQn_Type)fr_st_uart_routes[uart_idx((h)->Instance)].irq)
#define uart_trig_tx(h) (fr_st_uart_routes[uart_idx((h)->Instance)].dma_tx)
#define uart_trig_rx(h) (fr_st_uart_routes[uart_idx((h)->Instance)].dma_rx)
#else
static int uart_idx(USART_TypeDef *u) { return u == FR_UART0 ? 0 : -1; }
#define uart_irqn(h)    FR_UART_IRQn
#define uart_trig_tx(h) FR_DMA_UART_TX_TRIG
#define uart_trig_rx(h) FR_DMA_UART_RX_TRIG
#endif

HAL_StatusTypeDef HAL_UART_Init(UART_HandleTypeDef *h) {
  if (!h || uart_idx(h->Instance) < 0) return HAL_ERROR;       /* no pin map: only the backchannel UART's pins are routed. With one: only the UARTs the map routes */
  h->ReceptionType = 0;                                       /* as ST: a handle on the stack may hold anything here, and fr_uart_rx_done picks the callback by it */
  HAL_UART_MspInit(h);
  { __typeof__(FR_DLUART(h->Instance)) u = FR_DLUART(h->Instance);
#ifdef FR_ST_ROUTES
  const fr_st_route_t *rt = &fr_st_uart_routes[uart_idx(h->Instance)];
  DL_UART_Main_reset(u); DL_UART_Main_enablePower(u); delay_cycles(FR_PWREN_CYCLES);
  if (rt->cm[0] != 0xFF) DL_GPIO_initPeripheralOutputFunction(rt->cm[0], rt->pf[0]);
  if (rt->cm[1] != 0xFF) DL_GPIO_initPeripheralInputFunction(rt->cm[1], rt->pf[1]);
#elif defined(__MSPM0G5187__)
  DL_UART_Main_reset(u); DL_UART_Main_enablePower(u); delay_cycles(FR_PWREN_CYCLES);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM21, IOMUX_PINCM21_PF_UC0_TX);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM22, IOMUX_PINCM22_PF_UC0_RX);
#else
  DL_UART_Main_reset(u); DL_UART_Main_enablePower(u); delay_cycles(FR_PWREN_CYCLES);
#if defined(__MSPM0L2228__) || defined(FR_SMALL)
  DL_GPIO_initPeripheralOutputFunction(FR_UART_TX_PINCM, FR_UART_TX_FUNC);
  DL_GPIO_initPeripheralInputFunction(FR_UART_RX_PINCM, FR_UART_RX_FUNC);
#else
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM21, IOMUX_PINCM21_PF_UART0_TX);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM22, IOMUX_PINCM22_PF_UART0_RX);
#endif
#endif
  static const DL_UART_Main_ClockConfig cc = { .clockSel = DL_UART_MAIN_CLOCK_BUSCLK, .divideRatio = DL_UART_MAIN_CLOCK_DIVIDE_RATIO_1 };
  DL_UART_Main_setClockConfig(u, &cc);
  DL_UART_Main_Config c = { .mode = DL_UART_MAIN_MODE_NORMAL, .direction = DL_UART_MAIN_DIRECTION_TX_RX, .flowControl = DL_UART_MAIN_FLOW_CONTROL_NONE,
    .parity = h->Init.Parity == UART_PARITY_EVEN ? DL_UART_MAIN_PARITY_EVEN : h->Init.Parity == UART_PARITY_ODD ? DL_UART_MAIN_PARITY_ODD : DL_UART_MAIN_PARITY_NONE,
    .wordLength = h->Init.WordLength == UART_WORDLENGTH_7B ? DL_UART_MAIN_WORD_LENGTH_7_BITS : DL_UART_MAIN_WORD_LENGTH_8_BITS,
    .stopBits = h->Init.StopBits == UART_STOPBITS_2 ? DL_UART_MAIN_STOP_BITS_TWO : DL_UART_MAIN_STOP_BITS_ONE };
  DL_UART_Main_init(u, &c);
  DL_UART_Main_setOversampling(u, DL_UART_OVERSAMPLING_RATE_16X);
  uint32_t baud = h->Init.BaudRate ? h->Init.BaudRate : 115200u;
  uint32_t x = (FR_UARTCLK_HZ(h->Instance) * 4u + baud / 2u) / baud;   /* divisor in 1/64 units: clk / (16 * baud) * 64; the block's bus clock (ULPCLK, or MCLK for a block in PD1) */
  DL_UART_Main_setBaudRateDivisor(u, x >> 6, x & 63u);
  DL_UART_Main_enableFIFOs(u);
  DL_UART_Main_setRXFIFOThreshold(u, DL_UART_RX_FIFO_LEVEL_ONE_ENTRY);
  DL_UART_Main_setTXFIFOThreshold(u, DL_UART_TX_FIFO_LEVEL_EMPTY);
  DL_UART_Main_enable(u);
  h->gState = h->RxState = HAL_UART_STATE_READY; h->ErrorCode = 0;
  g_uart[uart_idx(h->Instance)] = h;
  if (h->Instance == FR_UART0 || !g_console) g_console = h;
  }
  return HAL_OK;
}
/* Wait for the end-of-transmission flag (the last bit left the shifter) for at most eight frames (the FIFO's four entries and the shifter, doubled) at the real CPU clock; 0 when it never came. */
static int uart_wait_eot(UART_HandleTypeDef *h) {
  uint32_t baud = h->Init.BaudRate ? h->Init.BaudRate : 115200u;
  uint32_t spins = (uint32_t)(((uint64_t)fr_clk.mclk * 12u * 8u) / baud / 32u) + 64u;
  for (uint32_t g = 0; g < spins; g++) {
    if (DL_UART_Main_getRawInterruptStatus(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_EOT_DONE)) return 1;
    delay_cycles(32);
  }
  return 0;
}
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n, uint32_t to) {
  uint32_t t0 = uwTick;
  if (!h || !d || !n) return HAL_ERROR;                    /* ST: a NULL buffer or length 0 is HAL_ERROR; it used to send what sat at address 0 and return HAL_OK */
  DL_UART_Main_clearInterruptStatus(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_EOT_DONE);
  for (uint16_t i = 0; i < n; i++) {
    while (DL_UART_Main_isTXFIFOFull(FR_DLUART(h->Instance))) if (timed_out(t0, to)) return HAL_TIMEOUT;
    DL_UART_Main_transmitData(FR_DLUART(h->Instance), d[i]);
  }
  /* ST waits for TC. The end-of-transmission flag says the last bit left the shifter; STAT.BUSY also counts a receive in progress, and a receive line held at a mid level
     (the DAC on PA11 is wired to it) keeps BUSY set for ever, which cost 1 s per character before. */
  if (n) {      /* the flag comes within one frame of the FIFO emptying; wait three frames (CPU cycles at the real clock, 32 per spin), then report the timeout as ST does: the last byte is not known to be out */
    uint32_t baud = h->Init.BaudRate ? h->Init.BaudRate : 115200u;
    uint32_t spins = (uint32_t)(((uint64_t)fr_clk.mclk * 12u * 3u) / baud / 32u) + 64u, g = 0;
    while (!DL_UART_Main_getRawInterruptStatus(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_EOT_DONE)) {
      if (timed_out(t0, to)) return HAL_TIMEOUT;
      if (DL_UART_Main_isTXFIFOEmpty(FR_DLUART(h->Instance))) { delay_cycles(32); if (++g > spins) { return HAL_TIMEOUT; } }
    }
  }
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive(UART_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) {
  uint32_t t0 = uwTick;
  if (!h || !d || !n) return HAL_ERROR;
  for (uint16_t i = 0; i < n; i++) {
    while (DL_UART_Main_isRXFIFOEmpty(FR_DLUART(h->Instance))) if (timed_out(t0, to)) return HAL_TIMEOUT;
    d[i] = DL_UART_Main_receiveData(FR_DLUART(h->Instance));
  }
  return HAL_OK;
}
/* __HAL_UART_GET_FLAG and the clear macros: the chip's raw interrupt status holds the four error flags until they are cleared here. */
static uint32_t uart_err_bit(uint32_t flag) {
  if (flag == UART_FLAG_ORE || flag == UART_CLEAR_OREF) return DL_UART_MAIN_INTERRUPT_OVERRUN_ERROR;
  if (flag == UART_FLAG_FE || flag == UART_CLEAR_FEF) return DL_UART_MAIN_INTERRUPT_FRAMING_ERROR;
  if (flag == UART_FLAG_PE || flag == UART_CLEAR_PEF) return DL_UART_MAIN_INTERRUPT_PARITY_ERROR;
  if (flag == UART_FLAG_NE || flag == UART_CLEAR_NEF) return DL_UART_MAIN_INTERRUPT_NOISE_ERROR;
  return 0;
}
uint32_t fr_uart_get_flag(UART_HandleTypeDef *h, uint32_t flag) {
  uint32_t e = uart_err_bit(flag);
  if (!h || uart_idx(h->Instance) < 0) return 0;
  if (e) return DL_UART_Main_getRawInterruptStatus(FR_DLUART(h->Instance), e) != 0;
  if (flag == UART_FLAG_RXNE) return !DL_UART_Main_isRXFIFOEmpty(FR_DLUART(h->Instance));
  if (flag == UART_FLAG_TXE) return !DL_UART_Main_isTXFIFOFull(FR_DLUART(h->Instance));
  if (flag == UART_FLAG_TC) return !DL_UART_Main_isBusy(FR_DLUART(h->Instance));
  return 0;
}
void fr_uart_clear_flag(UART_HandleTypeDef *h, uint32_t flag) {
  uint32_t e = uart_err_bit(flag);
  if (h && e && uart_idx(h->Instance) >= 0) DL_UART_Main_clearInterruptStatus(FR_DLUART(h->Instance), e);
}

HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n) {
  if (!h) return HAL_ERROR;
  if (h->gState != HAL_UART_STATE_READY) return HAL_BUSY;
  if (!d || !n) return HAL_ERROR;
  h->gState = HAL_UART_STATE_BUSY_TX; h->pTxBuffPtr = d; h->TxXferSize = n; h->TxXferCount = n;
  DL_UART_Main_clearInterruptStatus(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_EOT_DONE);   /* a blocking or DMA send leaves the raw flag set: enabling its interrupt at the end of this send would call back at once */
  NVIC_EnableIRQ(uart_irqn(h));
  DL_UART_Main_enableInterrupt(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_TX);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *h, uint8_t *d, uint16_t n) {
  if (!h) return HAL_ERROR;
  if (h->RxState != HAL_UART_STATE_READY) return HAL_BUSY;
  if (!d || !n) return HAL_ERROR;
  h->RxState = HAL_UART_STATE_BUSY_RX; h->pRxBuffPtr = d; h->RxXferSize = n; h->RxXferCount = n;
  NVIC_EnableIRQ(uart_irqn(h));
  DL_UART_Main_enableInterrupt(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_RX);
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
#ifdef FR_TINY
  (void)h; (void)d; (void)n; return HAL_ERROR;      /* the C1104 DMA has no UART trigger (FAQ) */
#endif
  if (!h) return HAL_ERROR;
  if (h->gState != HAL_UART_STATE_READY) return HAL_BUSY;
  if (!d || n == 0) return HAL_ERROR;
  h->gState = HAL_UART_STATE_BUSY_TX; h->fr_dma_tx = 1; h->TxXferSize = n; g_dma_tx = h;
  DL_UART_Main_clearInterruptStatus(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_EOT_DONE);
#ifndef __MSPM0G5187__
  ((UART_Regs *)h->Instance)->DMA_TRIG_TX.ICLR = 0xFFFFFFFFu;
#endif
  NVIC_EnableIRQ(DMA_INT_IRQn);
  dma_start(0, uart_trig_tx(h), (uint32_t)d, (uint32_t)&h->Instance->TDR, 1, n);
  DL_UART_Main_enableDMATransmitEvent(FR_DLUART(h->Instance));
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Receive_DMA(UART_HandleTypeDef *h, uint8_t *d, uint16_t n) {
#ifdef FR_TINY
  (void)h; (void)d; (void)n; return HAL_ERROR;
#endif
  if (!h) return HAL_ERROR;
  if (h->RxState != HAL_UART_STATE_READY) return HAL_BUSY;
  if (!d || n == 0) return HAL_ERROR;
  h->RxState = HAL_UART_STATE_BUSY_RX; h->fr_dma_rx = 1; h->RxXferSize = n; g_dma_rx = h;
  DL_UART_Main_clearInterruptStatus(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_RX_TIMEOUT_ERROR);
#ifndef FR_BREAK_DMA_STRAY_BYTE   /* build with -DFR_BREAK_DMA_STRAY_BYTE to prove the self-test goes red without the fix */
  /* Cause of the stale first byte: after bytes were received by interrupt, the UART's RX trigger for the DMA (DMA_TRIG_RX.RIS bit 10)
     is latched and writing its ICLR did not clear it (read back 0x400 after); the first time the DMA event is switched on, the DMA makes one
     transfer within a microsecond and reads the empty FIFO (the byte left in the FIFO's ring from four bytes ago). Switch the event
     on with a one-byte throwaway transfer armed and let it take that read, then arm the real transfer with the event left on. */
  static volatile uint8_t stray;
  dma_start_x(1, uart_trig_rx(h), (uint32_t)&h->Instance->RDR, (uint32_t)&stray, 0, 1, 0);
  DL_UART_Main_enableDMAReceiveEvent(FR_DLUART(h->Instance), DL_UART_DMA_INTERRUPT_RX);
  delay_cycles(FR_CPUCLK_HZ / 50000u);                    /* 20 us; the stray read came within 1 poll (about a microsecond) */
  DL_DMA_disableChannel(DMA, 1);
  DL_DMA_clearInterruptStatus(DMA, 1u << 1);
  NVIC_ClearPendingIRQ(DMA_INT_IRQn);
  NVIC_EnableIRQ(DMA_INT_IRQn);
  dma_start(1, uart_trig_rx(h), (uint32_t)&h->Instance->RDR, (uint32_t)d, 0, n);
#else
  NVIC_EnableIRQ(DMA_INT_IRQn);
  dma_start(1, uart_trig_rx(h), (uint32_t)&h->Instance->RDR, (uint32_t)d, 0, n);
  DL_UART_Main_enableDMAReceiveEvent(FR_DLUART(h->Instance), DL_UART_DMA_INTERRUPT_RX);
#endif
  return HAL_OK;
}
HAL_StatusTypeDef HAL_UART_Abort(UART_HandleTypeDef *h) {
  DL_UART_Main_disableInterrupt(FR_DLUART(h->Instance), DL_UART_MAIN_INTERRUPT_TX | DL_UART_MAIN_INTERRUPT_RX | DL_UART_MAIN_INTERRUPT_EOT_DONE);
  DL_DMA_disableChannel(DMA, 0); DL_DMA_disableChannel(DMA, 1);
  h->gState = h->RxState = HAL_UART_STATE_READY; h->fr_dma_tx = h->fr_dma_rx = 0; h->ReceptionType = 0;
  return HAL_OK;
}
__weak void HAL_UART_MspInit(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { (void)h; }
__weak void HAL_UART_ErrorCallback(UART_HandleTypeDef *h) { (void)h; }

#if !defined(FR_SMALL) || defined(FR_WANT_UART_IRQ)
static void uart_irq(UART_HandleTypeDef *h, USART_TypeDef *blk) {
  __typeof__(FR_DLUART(blk)) u = FR_DLUART(blk);
  if (!h) { DL_UART_Main_clearInterruptStatus(u, 0xFFFFFFFFu); return; }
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
#if defined(FR_ST_ROUTES) && defined(__MSPM0G5187__)
/* one vector per UNICOMM block that can be a UART (UC2 is SPI only); each serves the handle of the ST instance routed to that block, and none when the block is an I2C or SPI */
static void uart_irq_blk(uint32_t base) { int k = uart_idx((USART_TypeDef *)base); uart_irq(k < 0 ? 0 : g_uart[k], (USART_TypeDef *)base); }
void UC0_IRQHandler(void) { uart_irq_blk(UC0_UART_BASE); }
void UC1_IRQHandler(void) { uart_irq_blk(UC1_UART_BASE); }
void UC3_IRQHandler(void) { uart_irq_blk(UC3_UART_BASE); }
#elif defined(FR_ST_ROUTES)
/* one vector per chip UART; each serves the handle of the ST instance routed to that block */
static void uart_irq_blk(uint32_t base) { int k = uart_idx((USART_TypeDef *)base); uart_irq(k < 0 ? 0 : g_uart[k], (USART_TypeDef *)base); }
void UART0_IRQHandler(void) { uart_irq_blk(UART0_BASE); }
#ifdef UART1_BASE
void UART1_IRQHandler(void) { uart_irq_blk(UART1_BASE); }
#endif
#ifdef UART2_BASE
void UART2_IRQHandler(void) { uart_irq_blk(UART2_BASE); }
#endif
#ifdef UART3_BASE
void UART3_IRQHandler(void) { uart_irq_blk(UART3_BASE); }
#endif
#ifdef UART4_BASE
void UART4_IRQHandler(void) { uart_irq_blk(UART4_BASE); }
#endif
#ifdef UART5_BASE
void UART5_IRQHandler(void) { uart_irq_blk(UART5_BASE); }
#endif
#ifdef UART6_BASE
void UART6_IRQHandler(void) { uart_irq_blk(UART6_BASE); }
#endif
#ifdef UART7_BASE
void UART7_IRQHandler(void) { uart_irq_blk(UART7_BASE); }
#endif
#elif defined(__MSPM0G5187__)
void UC0_IRQHandler(void) { uart_irq(g_uart[0], FR_UART0); }
#else
void UART0_IRQHandler(void) { uart_irq(g_uart[0], FR_UART0); }
#endif
#endif


/* ================= DMA: memory to memory on chip channel 2 (channels 0 and 1 belong to the UART calls) ================= */
#ifndef FR_M2M_CH
#define FR_M2M_CH 2                 /* the C1104 has one DMA channel (fr_small.h) */
#define FR_M2M_IIDX DL_DMA_EVENT_IIDX_DMACH2
#define FR_M2M_INT DL_DMA_INTERRUPT_CHANNEL2
#endif
static DMA_HandleTypeDef *g_dma2;
static uint32_t dma_width(uint32_t align, uint32_t byte, uint32_t half) { return align == half ? DL_DMA_WIDTH_HALF_WORD : align == byte ? DL_DMA_WIDTH_BYTE : DL_DMA_WIDTH_WORD; }
HAL_StatusTypeDef HAL_DMA_Init(DMA_HandleTypeDef *h) { h->State = HAL_DMA_STATE_READY; h->ErrorCode = 0; return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_DeInit(DMA_HandleTypeDef *h) { h->State = HAL_DMA_STATE_RESET; return HAL_OK; }
static HAL_StatusTypeDef dma_m2m(DMA_HandleTypeDef *h, uint32_t src, uint32_t dst, uint32_t len, int irq) {
  if (h->Init.Direction != DMA_MEMORY_TO_MEMORY) return HAL_ERROR;      /* peripheral requests go through the HAL_UART_*_DMA calls */
  uint32_t pw = h->Init.PeriphDataAlignment == DMA_PDATAALIGN_HALFWORD ? DL_DMA_WIDTH_HALF_WORD : h->Init.PeriphDataAlignment == DMA_PDATAALIGN_WORD ? DL_DMA_WIDTH_WORD : DL_DMA_WIDTH_BYTE;
  uint32_t mw = h->Init.MemDataAlignment == DMA_MDATAALIGN_HALFWORD ? DL_DMA_WIDTH_HALF_WORD : h->Init.MemDataAlignment == DMA_MDATAALIGN_WORD ? DL_DMA_WIDTH_WORD : DL_DMA_WIDTH_BYTE;
  DL_DMA_Config c = { .trigger = DMA_SOFTWARE_TRIG, .triggerType = DL_DMA_TRIGGER_TYPE_EXTERNAL, .transferMode = DL_DMA_SINGLE_BLOCK_TRANSFER_MODE,
    .extendedMode = DL_DMA_NORMAL_MODE, .srcWidth = (DL_DMA_WIDTH)pw, .destWidth = (DL_DMA_WIDTH)mw,
    .srcIncrement = h->Init.PeriphInc == DMA_PINC_ENABLE ? DL_DMA_ADDR_INCREMENT : DL_DMA_ADDR_UNCHANGED, .destIncrement = h->Init.MemInc == DMA_MINC_ENABLE ? DL_DMA_ADDR_INCREMENT : DL_DMA_ADDR_UNCHANGED };
  g_dma2 = h; h->State = HAL_DMA_STATE_BUSY;
  DL_DMA_initChannel(DMA, FR_M2M_CH, &c);
  DL_DMA_setSrcAddr(DMA, FR_M2M_CH, src); DL_DMA_setDestAddr(DMA, FR_M2M_CH, dst); DL_DMA_setTransferSize(DMA, FR_M2M_CH, len);
  DL_DMA_clearInterruptStatus(DMA, 1u << FR_M2M_CH);
  if (irq) { DL_DMA_enableInterrupt(DMA, 1u << FR_M2M_CH); NVIC_EnableIRQ(DMA_INT_IRQn); } else DL_DMA_disableInterrupt(DMA, 1u << FR_M2M_CH);   /* polled: no interrupt, no callback */
  DL_DMA_enableChannel(DMA, FR_M2M_CH);
  DL_DMA_startTransfer(DMA, FR_M2M_CH);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_DMA_Start_IT(DMA_HandleTypeDef *h, uint32_t src, uint32_t dst, uint32_t len) { return dma_m2m(h, src, dst, len, 1); }
HAL_StatusTypeDef HAL_DMA_Start(DMA_HandleTypeDef *h, uint32_t src, uint32_t dst, uint32_t len) { return dma_m2m(h, src, dst, len, 0); }
HAL_StatusTypeDef HAL_DMA_Abort(DMA_HandleTypeDef *h) { DL_DMA_disableChannel(DMA, FR_M2M_CH); h->State = HAL_DMA_STATE_READY; return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_Abort_IT(DMA_HandleTypeDef *h) { HAL_DMA_Abort(h); if (h->XferAbortCallback) h->XferAbortCallback(h); return HAL_OK; }
HAL_StatusTypeDef HAL_DMA_PollForTransfer(DMA_HandleTypeDef *h, uint32_t level, uint32_t to) {   /* reads the channel's own completion flag, so it works for HAL_DMA_Start (no interrupt) and for HAL_DMA_Start_IT */
  uint32_t t0 = uwTick;
  if (level != HAL_DMA_FULL_TRANSFER) return HAL_ERROR;                  /* no half-transfer flag on this DMA */
  while (!DL_DMA_getRawInterruptStatus(DMA, 1u << FR_M2M_CH)) { if (h->State != HAL_DMA_STATE_BUSY) return HAL_OK; if (timed_out(t0, to)) return HAL_TIMEOUT; }
  DL_DMA_clearInterruptStatus(DMA, 1u << FR_M2M_CH); h->State = HAL_DMA_STATE_READY;
  return HAL_OK;
}
void HAL_DMA_IRQHandler(DMA_HandleTypeDef *h) { (void)h; }
uint32_t HAL_DMA_GetError(DMA_HandleTypeDef *h) { return h->ErrorCode; }

/* ================= printf: TI's C library reaches the console through fputc and fputs, not write ================= */
/* ST code retargets with __io_putchar (GCC branch of its examples), fputc (the other branch) or its own _write (newlib's hook, which many
   projects define in main.c to send stdout where they want it); all end here. A program's own fputc wins (weak). */
#include <stdio.h>
extern int __io_putchar(int ch) __attribute__((weak));
extern int _write(int file, char *ptr, int len) __attribute__((weak));
static void console_put(const char *p, unsigned n) {
  if (_write) _write(1, (char *)(uintptr_t)p, (int)n);
  else if (__io_putchar) { for (unsigned i = 0; i < n; i++) __io_putchar((unsigned char)p[i]); }
  else if (g_console) HAL_UART_Transmit(g_console, (const uint8_t *)p, (uint16_t)n, 1000);        /* no retarget in the program: the console UART, if it is open */
}
__weak int fputc(int c, FILE *f) { (void)f; char ch = (char)c; console_put(&ch, 1); return c; }
__weak int fputs(const char *s, FILE *f) { (void)f; console_put(s, (unsigned)strlen(s)); return 0; }
/* The compiler turns printf("text\n") into puts("text") and printf("%c", c) into putchar(c); the library's own versions write to the debugger's
   host console and never reach the UART (found 2026-12-09: a constant line printed nothing while a formatted one did). */
__weak int puts(const char *s) { console_put(s, (unsigned)strlen(s)); console_put("\n", 1); return 0; }
__weak int putchar(int c) { char ch = (char)c; console_put(&ch, 1); return c; }

/* ================= DMA vector (UART TX and RX channels) ================= */
#if !defined(FR_SMALL) || defined(FR_WANT_DMA)
#ifdef __MSPM0G5187__
void fr_adc_dma_done(void);
#endif
void DMA_IRQHandler(void) {
  UART_HandleTypeDef *h;
  switch (DL_DMA_getPendingInterrupt(DMA)) {
#ifndef FR_BOARD_C1104                  /* no UART DMA on the C1104: channel 0 carries the memory copy */
    case DL_DMA_EVENT_IIDX_DMACH0:
      h = g_dma_tx ? g_dma_tx : g_uart[0];
      DL_UART_Main_disableDMATransmitEvent(FR_DLUART(h ? h->Instance : FR_UART0));
      DL_DMA_disableInterrupt(DMA, DL_DMA_INTERRUPT_CHANNEL0);
      if (h) { /* ST's TC fires when the last byte has left the shifter: wait for it, then call back */
        int done = uart_wait_eot(h);      /* the end-of-transmission flag, bounded: STAT.BUSY would also count a receive line held off idle */
        h->gState = HAL_UART_STATE_READY; h->fr_dma_tx = 0;
        if (done) HAL_UART_TxCpltCallback(h); else { h->ErrorCode |= 1u; HAL_UART_ErrorCallback(h); } }
      break;
#endif
    case DL_DMA_EVENT_IIDX_DMACH1:
      h = g_dma_rx ? g_dma_rx : g_uart[0];
      DL_UART_Main_disableDMAReceiveEvent(FR_DLUART(h ? h->Instance : FR_UART0), DL_UART_DMA_INTERRUPT_RX);
      DL_DMA_disableInterrupt(DMA, DL_DMA_INTERRUPT_CHANNEL1);
      if (h) { h->RxState = HAL_UART_STATE_READY; h->fr_dma_rx = 0; fr_uart_rx_done(h); }
      break;
#ifdef __MSPM0G5187__
    case DL_DMA_EVENT_IIDX_DMACH4: fr_adc_dma_done(); break;       /* the ADC result transfer (stm32_hal_adc_g5187.inc) */
#endif
    case FR_M2M_IIDX:
      DL_DMA_disableInterrupt(DMA, FR_M2M_INT);
      if (g_dma2) { g_dma2->State = HAL_DMA_STATE_READY; if (g_dma2->XferCpltCallback) g_dma2->XferCpltCallback(g_dma2); }
      break;
    default: break;
  }
}
#endif

#if FR_HAS_I2C
/* ================= I2C (controller, blocking) ================= */
#ifdef __MSPM0G5187__
#include "stm32_hal_unicomm.inc"   /* UNICOMM I2C and SPI */
#else
HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *h) {
  if (!h) return HAL_ERROR;
  I2C_Regs *i = h->Instance;
#ifdef FR_ST_ROUTES
  const fr_st_route_t *rt = fr_st_route(fr_st_i2c_routes, i);
  if (!rt) return HAL_ERROR;                               /* not an I2C the project's pin map routes */
  HAL_I2C_MspInit(h);
  DL_I2C_reset(i); DL_I2C_enablePower(i); delay_cycles(FR_PWREN_CYCLES);
  for (int k = 0; k < 2; k++) {                            /* SDA, SCL: open drain with the pad's pull-up, as below */
    DL_GPIO_initPeripheralInputFunctionFeatures(rt->cm[k], rt->pf[k], DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
    DL_GPIO_enableHiZ(rt->cm[k]);
  }
#else
  if (i != I2C1) return HAL_ERROR;                         /* routed: PB2 SCL, PB3 SDA */
  HAL_I2C_MspInit(h);
  DL_I2C_reset(i); DL_I2C_enablePower(i); delay_cycles(FR_PWREN_CYCLES);
  DL_GPIO_initPeripheralInputFunctionFeatures(IOMUX_PINCM16, IOMUX_PINCM16_PF_I2C1_SDA, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_initPeripheralInputFunctionFeatures(IOMUX_PINCM15, IOMUX_PINCM15_PF_I2C1_SCL, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_GPIO_enableHiZ(IOMUX_PINCM16); DL_GPIO_enableHiZ(IOMUX_PINCM15);
#endif
  static const DL_I2C_ClockConfig cc = { .clockSel = DL_I2C_CLOCK_BUSCLK, .divideRatio = DL_I2C_CLOCK_DIVIDE_1 };
  DL_I2C_setClockConfig(i, &cc);
  DL_I2C_disableAnalogGlitchFilter(i);
  DL_I2C_setTimerPeriod(i, (uint8_t)fr_clk_i2c_tpr(h->Init.ClockSpeed, h->Init.Timing));   /* ST's ClockSpeed, or its Timing word decoded to a bus speed */
  fr_trk_i2c = h;
  DL_I2C_enableControllerClockStretching(i);
  DL_I2C_setControllerTXFIFOThreshold(i, DL_I2C_TX_FIFO_LEVEL_BYTES_1);
  DL_I2C_setControllerRXFIFOThreshold(i, DL_I2C_RX_FIFO_LEVEL_BYTES_1);
  DL_I2C_enableController(i);
  h->ErrorCode = 0; h->State = HAL_I2C_STATE_READY;      /* ST: READY after Init (a program that polls GetState before its first call waited for ever) */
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
      stop ? DL_I2C_CONTROLLER_STOP_ENABLE : DL_I2C_CONTROLLER_STOP_DISABLE, DL_I2C_CONTROLLER_ACK_DISABLE);   /* ACK off: the bit stays set, and the next read would acknowledge its last byte (the target can then hold SDA low) */
  for (;;) {
    uint32_t r = DL_I2C_getRawInterruptStatus(i, 0xFFFFFFFFu);
    if (r & I2C_FAIL) { h->ErrorCode = HAL_I2C_ERROR_AF; DL_I2C_flushControllerTXFIFO(i); i2c_finish(h, t0, 20, stop); return HAL_ERROR; }
    if (n && (r & DL_I2C_INTERRUPT_CONTROLLER_TX_DONE)) break;
    if (!n && !(DL_I2C_getControllerStatus(i) & (DL_I2C_CONTROLLER_STATUS_BUSY | DL_I2C_CONTROLLER_STATUS_BUSY_BUS)) && (r & (DL_I2C_INTERRUPT_CONTROLLER_STOP | DL_I2C_INTERRUPT_CONTROLLER_TX_DONE))) break;   /* address only (IsDeviceReady): done when the bus is idle again */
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
  uint8_t buf[2 + 256]; if (!d || !n || n > 256) return HAL_ERROR;      /* one burst: address bytes then data; ST: a NULL buffer or length 0 is HAL_ERROR */
  uint16_t k = memaddr(buf, mem, sz); memcpy(buf + k, d, n);
  h->ErrorCode = 0; return i2c_write(h, a >> 1, buf, k + n, 1, uwTick, to);
}
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h, uint16_t a, uint16_t mem, uint16_t sz, uint8_t *d, uint16_t n, uint32_t to) {
  uint8_t buf[2]; uint16_t k = memaddr(buf, mem, sz); uint32_t t0 = uwTick;
  if (!d || !n) return HAL_ERROR;
  h->ErrorCode = 0;
  HAL_StatusTypeDef s = i2c_write(h, a >> 1, buf, k, 0, t0, to);   /* no STOP: the read starts with a repeated start */
  if (s != HAL_OK) return s;
  return i2c_read(h, a >> 1, d, n, t0, to);
}
HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *h, uint16_t a, uint32_t trials, uint32_t to) {
  for (uint32_t t = 0; t < trials; t++) { h->ErrorCode = 0; if (i2c_write(h, a >> 1, 0, 0, 1, uwTick, to) == HAL_OK) return HAL_OK; }   /* address only: no byte reaches the device (a zero byte moved some devices' register pointers) */
  return HAL_ERROR;
}


#endif /* __MSPM0G5187__ */
__weak void HAL_I2C_MspInit(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *h) { (void)h; }
__weak void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *h) { (void)h; }
void HAL_I2C_EV_IRQHandler(I2C_HandleTypeDef *h) { (void)h; }
void HAL_I2C_ER_IRQHandler(I2C_HandleTypeDef *h) { (void)h; }
#ifdef __MSPM0G5187__
HAL_StatusTypeDef HAL_I2C_DeInit(I2C_HandleTypeDef *h) { DL_I2CC_disable(fr_uc(h->Instance)); return HAL_OK; }
#else
HAL_StatusTypeDef HAL_I2C_DeInit(I2C_HandleTypeDef *h) { DL_I2C_disableController(h->Instance); return HAL_OK; }
#endif
/* _IT and _DMA forms run to the end inside the call, then the callback runs, in the caller's context */
#define I2C_ASYNC(NAME, CALL, CB) HAL_StatusTypeDef NAME { HAL_StatusTypeDef s = CALL; h->State = HAL_I2C_STATE_READY; if (s == HAL_OK) CB(h); else HAL_I2C_ErrorCallback(h); return s; }
I2C_ASYNC(HAL_I2C_Master_Transmit_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n), HAL_I2C_Master_Transmit(h, a, d, n, 1000), HAL_I2C_MasterTxCpltCallback)
I2C_ASYNC(HAL_I2C_Master_Receive_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n), HAL_I2C_Master_Receive(h, a, d, n, 1000), HAL_I2C_MasterRxCpltCallback)
I2C_ASYNC(HAL_I2C_Master_Transmit_DMA(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n), HAL_I2C_Master_Transmit(h, a, d, n, 1000), HAL_I2C_MasterTxCpltCallback)
I2C_ASYNC(HAL_I2C_Master_Receive_DMA(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n), HAL_I2C_Master_Receive(h, a, d, n, 1000), HAL_I2C_MasterRxCpltCallback)
I2C_ASYNC(HAL_I2C_Mem_Write_IT(I2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t s2, uint8_t *d, uint16_t n), HAL_I2C_Mem_Write(h, a, m, s2, d, n, 1000), HAL_I2C_MemTxCpltCallback)
I2C_ASYNC(HAL_I2C_Mem_Read_IT(I2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t s2, uint8_t *d, uint16_t n), HAL_I2C_Mem_Read(h, a, m, s2, d, n, 1000), HAL_I2C_MemRxCpltCallback)
I2C_ASYNC(HAL_I2C_Mem_Write_DMA(I2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t s2, uint8_t *d, uint16_t n), HAL_I2C_Mem_Write(h, a, m, s2, d, n, 1000), HAL_I2C_MemTxCpltCallback)
I2C_ASYNC(HAL_I2C_Mem_Read_DMA(I2C_HandleTypeDef *h, uint16_t a, uint16_t m, uint16_t s2, uint8_t *d, uint16_t n), HAL_I2C_Mem_Read(h, a, m, s2, d, n, 1000), HAL_I2C_MemRxCpltCallback)
#endif /* FR_HAS_I2C */
#if FR_HAS_SPI
/* ================= SPI (controller, blocking) ================= */
#ifndef __MSPM0G5187__
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef *h) {
  if (!h) return HAL_ERROR;
  SPI_Regs *s = FR_DLSPI(h->Instance);
#ifdef FR_ST_ROUTES
  const fr_st_route_t *rt = fr_st_route(fr_st_spi_routes, s);
  if (!rt) return HAL_ERROR;                               /* not an SPI the project's pin map routes */
#else
  if (h->Instance != SPI1) return HAL_ERROR;               /* routed: PB9 SCLK, PB8 PICO, PB7 POCI; chip select stays a GPIO */
#endif
  HAL_SPI_MspInit(h);
  DL_SPI_reset(s); DL_SPI_enablePower(s); delay_cycles(FR_PWREN_CYCLES);
#ifdef FR_ST_ROUTES
  DL_GPIO_initPeripheralOutputFunction(rt->cm[0], rt->pf[0]);       /* SCLK, PICO, POCI; chip select stays a GPIO */
  DL_GPIO_initPeripheralOutputFunction(rt->cm[1], rt->pf[1]);
  DL_GPIO_initPeripheralInputFunction(rt->cm[2], rt->pf[2]);
#elif defined(__MSPM0L2228__)
  DL_GPIO_initPeripheralOutputFunction(FR_SPI_SCLK_PINCM, FR_SPI_SCLK_FUNC);
  DL_GPIO_initPeripheralOutputFunction(FR_SPI_PICO_PINCM, FR_SPI_PICO_FUNC);
  DL_GPIO_initPeripheralInputFunction(FR_SPI_POCI_PINCM, FR_SPI_POCI_FUNC);
#else
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM26, IOMUX_PINCM26_PF_SPI1_SCLK);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM25, IOMUX_PINCM25_PF_SPI1_PICO);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM24, IOMUX_PINCM24_PF_SPI1_POCI);
#endif
  static const DL_SPI_ClockConfig cc = { .clockSel = DL_SPI_CLOCK_BUSCLK, .divideRatio = DL_SPI_CLOCK_DIVIDE_RATIO_1 };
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
  DL_SPI_enableLoopbackMode(s);                            /* the block joins its output to its input: a loopback test needs no wire */
#endif
  DL_SPI_enable(s);
  h->ErrorCode = 0; h->State = HAL_SPI_STATE_READY;
  return HAL_OK;
}
HAL_StatusTypeDef fr_spi_xfer(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n, uint32_t to) {   /* the public calls check their arguments, below */
  uint32_t t0 = uwTick;
  for (uint16_t k = 0; k < n; k++) {
    DL_SPI_transmitData8(FR_DLSPI(h->Instance), tx ? tx[k] : 0xFFu);
    while (DL_SPI_isRXFIFOEmpty(FR_DLSPI(h->Instance))) if (timed_out(t0, to)) return HAL_TIMEOUT;
    uint8_t b = DL_SPI_receiveData8(FR_DLSPI(h->Instance)); if (rx) rx[k] = b;
  }
  while (DL_SPI_isBusy(FR_DLSPI(h->Instance))) if (timed_out(t0, to)) return HAL_TIMEOUT;
  return HAL_OK;
}
#endif /* the UNICOMM versions are in stm32_hal_unicomm.inc */
/* ST: a NULL buffer or length 0 is HAL_ERROR (each of the three calls returned HAL_OK having moved nothing, or read address 0) */
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) { return (!h || !d || !n) ? HAL_ERROR : fr_spi_xfer(h, d, 0, n, to); }
HAL_StatusTypeDef HAL_SPI_Receive(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to) { return (!h || !d || !n) ? HAL_ERROR : fr_spi_xfer(h, 0, d, n, to); }
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n, uint32_t to) { return (!h || !tx || !rx || !n) ? HAL_ERROR : fr_spi_xfer(h, tx, rx, n, to); }


__weak void HAL_SPI_MspInit(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_RxCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_TxHalfCpltCallback(SPI_HandleTypeDef *h) { (void)h; }
__weak void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *h) { (void)h; }
void HAL_SPI_IRQHandler(SPI_HandleTypeDef *h) { (void)h; }
#ifdef __MSPM0G5187__
HAL_StatusTypeDef HAL_SPI_DeInit(SPI_HandleTypeDef *h) { DL_SPI_disable(fr_uc(h->Instance)); return HAL_OK; }
#else
HAL_StatusTypeDef HAL_SPI_DeInit(SPI_HandleTypeDef *h) { DL_SPI_disable(FR_DLSPI(h->Instance)); return HAL_OK; }
#endif
HAL_StatusTypeDef HAL_SPI_DMAPause(SPI_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_DMAResume(SPI_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_DMAStop(SPI_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_SPI_Abort(SPI_HandleTypeDef *h) { (void)h; return HAL_OK; }
/* ST's speed change by register: MODIFY_REG(hspi.Instance->CR1, SPI_BAUDRATEPRESCALER_256, SPI_BAUDRATEPRESCALER_n) (stm32_hal_compat.h sends it here).
   The layer's prescaler names are the divisors themselves (2 to 256), so `set` is the new divisor. The block is stopped for the write, as HAL_SPI_Init
   sets it, and the handle that owns the block keeps the new value for a later clock change. A write with no prescaler in it (other CR1 bits) changes nothing. */
void fr_spi_cr1_modify(const void *cr1, uint32_t clear, uint32_t set) {
  SPI_TypeDef *inst = (SPI_TypeDef *)((uintptr_t)cr1 - offsetof(SPI_TypeDef, CR1));
  uint32_t pre = set & 0x1FEu; (void)clear;
  if (!pre || (pre & (pre - 1u))) return;                  /* not one of the prescaler names */
#ifdef __MSPM0G5187__
  UNICOMM_Inst_Regs *s = fr_uc(inst);
#else
  SPI_Regs *s = FR_DLSPI(inst);
#endif
  if (!DL_SPI_isEnabled(s)) return;                        /* before HAL_SPI_Init: Init sets the rate from the handle */
  for (uint32_t g = 0; DL_SPI_isBusy(s) && g < 100000u; g++) { }
  DL_SPI_disable(s); DL_SPI_setBitRateSerialClockDivider(s, fr_clk_spi_scr(pre)); DL_SPI_enable(s);
  SPI_HandleTypeDef *h = (SPI_HandleTypeDef *)fr_trk_spi;
  if (h && h->Instance == inst) h->Init.BaudRatePrescaler = pre;
}
/* the _IT and _DMA forms: the transfer runs to its end inside the call, then the callback runs, in the caller's context */
#define SPI_ASYNC(NAME, CALL, CB) HAL_StatusTypeDef NAME { HAL_StatusTypeDef s = CALL; h->State = HAL_SPI_STATE_READY; if (s == HAL_OK) CB(h); else HAL_SPI_ErrorCallback(h); return s; }
SPI_ASYNC(HAL_SPI_Transmit_IT(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n), HAL_SPI_Transmit(h, d, n, 1000), HAL_SPI_TxCpltCallback)
SPI_ASYNC(HAL_SPI_Receive_IT(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n), HAL_SPI_Receive(h, d, n, 1000), HAL_SPI_RxCpltCallback)
SPI_ASYNC(HAL_SPI_TransmitReceive_IT(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n), HAL_SPI_TransmitReceive(h, tx, rx, n, 1000), HAL_SPI_TxRxCpltCallback)
SPI_ASYNC(HAL_SPI_Transmit_DMA(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n), HAL_SPI_Transmit(h, d, n, 1000), HAL_SPI_TxCpltCallback)
SPI_ASYNC(HAL_SPI_Receive_DMA(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n), HAL_SPI_Receive(h, d, n, 1000), HAL_SPI_RxCpltCallback)
SPI_ASYNC(HAL_SPI_TransmitReceive_DMA(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n), HAL_SPI_TransmitReceive(h, tx, rx, n, 1000), HAL_SPI_TxRxCpltCallback)
#endif /* FR_HAS_SPI */
/* ================= ADC ================= */
/* Results come from conversion memories MEM0..MEMn-1, one per configured rank, read back in rank order by GetValue. */
#ifdef FR_WANT_VREFBUF
#include "stm32_hal_vrefbuf.inc"   /* VREFBUF on the chip's internal 2.5 V reference: every memory below takes FR_ADC_REF (built only when the program calls a VREFBUF name) */
#else
#define FR_ADC_REF DL_ADC12_REFERENCE_VOLTAGE_VDDA
#endif
#if defined(__MSPM33C321A__)   /* the coverage harness builds the MSPM33 with the G5187 layer path (-D__MSPM0G5187__); its ADC block is another one */
#include "stm32_hal_adc_none.inc"
#elif defined(__MSPM0G5187__)
#include "stm32_hal_adc_trig.inc"    /* a timer as the ADC trigger: shared by the LP-MSPM0G5187 file and the code below */
#include "stm32_hal_adc_g5187.inc"   /* the LP-MSPM0G5187's ADC: channel map, watchdog, timer trigger, DMA (its own file; the code below is the LP-MSPM0G3507's) */
#ifdef FR_WANT_INJ
/* injected conversions: the ADC here has no second trigger and no preemption of the sequence the layer already builds for it (stm32_hal_inj.inc has the design); the config call says so */
__weak void HAL_ADCEx_InjectedConvCpltCallback(ADC_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_ADCEx_InjectedConfigChannel(ADC_HandleTypeDef *h, ADC_InjectionConfTypeDef *c) { (void)h; (void)c; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADCEx_InjectedStart(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADCEx_InjectedStart_IT(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADCEx_InjectedStop(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADCEx_InjectedStop_IT(ADC_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_ADCEx_InjectedPollForConversion(ADC_HandleTypeDef *h, uint32_t t) { (void)h; (void)t; return HAL_ERROR; }
uint32_t HAL_ADCEx_InjectedGetValue(ADC_HandleTypeDef *h, uint32_t r) { (void)h; (void)r; return 0u; }
#endif
#else
#include "stm32_hal_adc_trig.inc"    /* a timer as the ADC trigger: shared by the LP-MSPM0G5187 file and the code below */
#ifdef __MSPM0G5187__
/* ST channel -> chip ADC channel, GPIO port (0 A, 1 B) and pin: the chip inputs that reach LaunchPad header pins, in order. Chip channels and pins from
   SysConfig's solver and TI's ADC examples; header pins from the board's header table. Chip channels 0 (PA20, SWCLK) and 1 are not offered. */
static const struct { uint8_t ch, port, pin; } adc_map[12] = { {2,0,25}, {4,1,25}, {5,1,24}, {7,0,22}, {9,1,19}, {10,1,18}, {11,1,17}, {14,0,16}, {15,0,15}, {16,0,14}, {17,0,13}, {18,0,12} };
#else
static const uint8_t adc_pa[4] = { 27, 26, 25, 24 };
#endif
/* The conversion state is kept per hardware ADC (slot 0 ADC0, slot 1 ADC1): each interrupt handler serves the handle that owns its ADC. */
#define FR_NADC 2
static ADC_HandleTypeDef *g_adc_h[FR_NADC];
static uint32_t adc_ix(const ADC_TypeDef *a) {
#ifdef ADC1_BASE
  return a == (const ADC_TypeDef *)ADC1_BASE ? 1u : 0u;
#else
  (void)a; return 0u;
#endif
}
static void adc_own(ADC_HandleTypeDef *h) { for (uint32_t i = 0; i < FR_NADC; i++) if (g_adc_h[i] == h) g_adc_h[i] = 0; g_adc_h[adc_ix(h->Instance)] = h; }   /* a handle that moved to the other ADC leaves its old slot */
#if defined(__MSPM0G3519__) || defined(FR_ST_ADC_ROUTES)
#define FR_ADC_STANDIN 1
/* ST's ADC_CHANNEL_VREFINT: no ADC input reads an internal reference here, so the rank converts a harmless input and its result is replaced by the code the reference gives
   at a 3.3 V supply (1.2 V, 1,489 of 4,095): ST code that computes VDDA from it sees about 3.3 V, and a rank is still taken. A stand-in, not a measurement.
   ST's discontinuous mode (DiscontinuousConvMode ENABLE with several ranks): each HAL_ADC_Start converts the next rank, and a DMA transfer started with Start_DMA completes after the last. */
#define FR_ADC_VREFINT_CODE 1489u
static uint16_t g_vref_mask[FR_NADC];
static uint8_t g_disc_next[FR_NADC], g_disc_it[FR_NADC], g_disc_poll[FR_NADC];     /* g_disc_it: the conversions were started with Start_IT, each one ends with a callback; g_disc_poll: the rank was started by HAL_ADC_Start and its end is waited for by HAL_ADC_PollForConversion (no interrupt) */
#define adc_val(a, i) ((((g_vref_mask[adc_ix((const ADC_TypeDef *)(a))]) >> (i)) & 1u) ? FR_ADC_VREFINT_CODE : DL_ADC12_getMemResult((a), (DL_ADC12_MEM_IDX)(i)))
#define adc_disc(h) ((h)->Init.DiscontinuousConvMode == ENABLE && (h)->fr_n > 1u)
#else
#define adc_val(a, i) DL_ADC12_getMemResult((a), (DL_ADC12_MEM_IDX)(i))
#define adc_disc(h) 0
#endif
/* a DMA transfer lands in the program's buffer at the width its DMA handle names (ST: MemDataAlignment of the handle linked to the ADC); a buffer with no handle is words */
static void adc_store(ADC_HandleTypeDef *h, uint32_t i, uint32_t v) {
  uint32_t w = h->DMA_Handle ? ((DMA_HandleTypeDef *)h->DMA_Handle)->Init.MemDataAlignment : DMA_MDATAALIGN_WORD;
  if (w == DMA_MDATAALIGN_HALFWORD) ((uint16_t *)h->fr_dst)[i] = (uint16_t)v;
  else if (w == DMA_MDATAALIGN_BYTE) ((uint8_t *)h->fr_dst)[i] = (uint8_t)v;
  else ((uint32_t *)h->fr_dst)[i] = v;
}
#ifdef FR_ST_ADC_ROUTES
static const fr_st_adc_route_t *fr_st_adc_find(uint32_t base, uint32_t st_ch) { for (const fr_st_adc_route_t *r = fr_st_adc_routes; r->base; r++) if (r->base == base && r->st_ch == st_ch) return r; return 0; }
#endif
/* A timer-started ADC (ExternalTrigConv names a timer output, stm32_hal_adc_trig.inc): HAL_ADC_Start and _Start_IT subscribe the ADC to the timer's event and enable the converter;
   each event then starts one sequence. A discontinuous sequence starts each rank by software, so it refuses a timer trigger. */
static void adc_irq_on(ADC_HandleTypeDef *h) {
#if defined(__MSPM0G3519__) || (defined(FR_ST_ADC_ROUTES) && defined(ADC1_BASE))
  NVIC_EnableIRQ(h->Instance == (ADC_TypeDef *)ADC1_BASE ? ADC1_INT_IRQn : ADC0_INT_IRQn);
#else
  (void)h; NVIC_EnableIRQ(ADC0_INT_IRQn);
#endif
}
static int adc_trig_try(ADC_HandleTypeDef *h, int it, HAL_StatusTypeDef *st) {
  fr_adct_t d;
  if (fr_adct_decode(h, &d) <= 0) return 0;
  if (adc_disc(h)) { *st = HAL_ERROR; return 1; }
  *st = fr_adct_arm(h, &d);
  if (*st != HAL_OK) return 1;
  DL_ADC12_clearInterruptStatus(h->Instance, 0xFFFFFFFFu);
  if (it) { DL_ADC12_enableInterrupt(h->Instance, (uint32_t)(DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << (h->fr_n ? h->fr_n - 1u : 0u))); adc_irq_on(h); }
  DL_ADC12_enableConversions(h->Instance);
  return 1;
}
#define g_adc g_adc_h[adc_ix(h->Instance)]   /* the injected code names the handle of its own ADC (its local h) */
#include "stm32_hal_inj.inc"   /* injected conversions (FR_WANT_INJ); the guard and interrupt hooks below are empty macros without it */
#undef g_adc
__weak void HAL_ADC_MspInit(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *h) { (void)h; }
__weak void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *h) { (void)h; }
void HAL_ADC_IRQHandler(ADC_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *h) {
  if (!h) return HAL_ERROR;
  { fr_adct_t d; if (fr_adct_decode(h, &d) < 0) return HAL_ERROR; }   /* a trigger the chip cannot route is refused, not run as a software start */
  DL_ADC12_reset(h->Instance); DL_ADC12_enablePower(h->Instance); delay_cycles(FR_PWREN_CYCLES);
  DL_ADC12_ClockConfig cc = { .clockSel = DL_ADC12_CLOCK_ULPCLK, .freqRange = (DL_ADC12_CLOCK_FREQ_RANGE)fr_clk_adc_range(), .divideRatio = DL_ADC12_CLOCK_DIVIDE_8 };   /* ULPCLK / 8; the range code follows the real clock */
  DL_ADC12_setClockConfig(h->Instance, &cc);
#if defined(__MSPM0G5187__) || defined(FR_BOARD_C1104)
  delay_cycles(FR_CPUCLK_HZ / 500u);                       /* the ADC needs about 2 ms after power-up before its first conversion completes (a first conversion read 0 or never finished without it) */
#endif
  HAL_ADC_MspInit(h);
  h->fr_n = 0; h->fr_next = 0; h->State = 1; adc_own(h);
#ifdef FR_ADC_STANDIN
  { uint32_t x = adc_ix(h->Instance); g_vref_mask[x] = 0; g_disc_next[x] = 0; g_disc_it[x] = 0; g_disc_poll[x] = 0; }
#endif
  return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_DeInit(ADC_HandleTypeDef *h) { DL_ADC12_disableConversions(h->Instance); DL_ADC12_disablePower(h->Instance); return HAL_OK; }
#ifdef __MSPM0G3519__
/* The chip's second ADC reads PA15, the pad DAC0 drives, so ST's ADC-reads-the-DAC examples need no wire: the handle moves to ADC1 for that channel. */
static void fr_adc_use_adc1(ADC_HandleTypeDef *h) {
  ADC12_Regs *a = (ADC12_Regs *)ADC1_BASE;
  if (h->Instance == (ADC_TypeDef *)a) return;
  h->Instance = (ADC_TypeDef *)a; DL_ADC12_reset(a); DL_ADC12_enablePower(a); delay_cycles(FR_PWREN_CYCLES);
  DL_ADC12_ClockConfig cc = { .clockSel = DL_ADC12_CLOCK_ULPCLK, .freqRange = (DL_ADC12_CLOCK_FREQ_RANGE)fr_clk_adc_range(), .divideRatio = DL_ADC12_CLOCK_DIVIDE_8 };
  DL_ADC12_setClockConfig(a, &cc);
  DL_GPIO_initPeripheralAnalogFunction(FR_PINCM_A[15] - 1);
}
#endif
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c) {
  uint32_t chan;
  FR_INJ_GUARD(h)
  if (c->Rank == ADC_RANK_NONE) return HAL_OK;
#ifdef FR_ADC_STANDIN
  const int synth = c->Channel == ADC_CHANNEL_VREFINT;      /* the reference stand-in (above) */
#else
  const int synth = 0;
#endif
#ifdef FR_ST_ADC_ROUTES
  /* the pin map gave each ST ADC channel of the project a chip ADC input and a pad: the route says which */
  const fr_st_adc_route_t *ar = fr_st_adc_find((uint32_t)(uintptr_t)h->Instance, c->Channel);
  if (ar) { chan = ar->ti_ch; DL_GPIO_initPeripheralAnalogFunction(ar->cm); }
  else if (synth) chan = FR_ADC_TEMP_CH;
  else if (c->Channel == ADC_CHANNEL_TEMPSENSOR && (uint32_t)(uintptr_t)h->Instance == (uint32_t)ADC0_BASE) chan = FR_ADC_TEMP_CH;   /* the sensor is on the first ADC only */
  else return HAL_ERROR;                                     /* a channel with no route has no pad */
#else
  if (synth || c->Channel == ADC_CHANNEL_TEMPSENSOR) chan = FR_ADC_TEMP_CH;
#ifdef __MSPM0G5187__
  else if (c->Channel > 11) return HAL_ERROR;                 /* no input (ADC_CHANNEL_VREFINT, VBAT and the rest) */
  else { chan = adc_map[c->Channel].ch; DL_GPIO_initPeripheralAnalogFunction((adc_map[c->Channel].port ? FR_PINCM_B[adc_map[c->Channel].pin] : FR_PINCM_A[adc_map[c->Channel].pin]) - 1u); }
#else
#ifdef __MSPM0G3519__
  else if (c->Channel == ADC_CHANNEL_4) { chan = 0; fr_adc_use_adc1(h); }   /* ST's channel for the pad its DAC drives (DAC_CHIPCONNECT): PA15, chip ADC1 channel 0 */
#endif
  else if (c->Channel > 3) return HAL_ERROR;
  else { chan = c->Channel; DL_GPIO_initPeripheralAnalogFunction(FR_PINCM_A[adc_pa[c->Channel]] - 1); }
#endif
#endif /* FR_ST_ADC_ROUTES */
  uint32_t idx = h->fr_n;                                   /* rank order is the order of the calls: ST's Rank numbers count 1.. in the same order */
  if (c->Rank >= 1 && c->Rank <= 16) idx = c->Rank - 1; 
  if (idx > 15) return HAL_ERROR;
#ifdef FR_ADC_STANDIN
  { uint32_t x = adc_ix(h->Instance); g_vref_mask[x] = (uint16_t)(synth ? (g_vref_mask[x] | (1u << idx)) : (g_vref_mask[x] & ~(1u << idx))); }
#endif
  adc_own(h);                                               /* the handle may have moved to the other ADC above */
  DL_ADC12_disableConversions(h->Instance);
  DL_ADC12_configConversionMem(h->Instance, (DL_ADC12_MEM_IDX)idx, chan, FR_ADC_REF,
      DL_ADC12_SAMPLE_TIMER_SOURCE_SCOMP0, DL_ADC12_AVERAGING_MODE_DISABLED, DL_ADC12_BURN_OUT_SOURCE_DISABLED,
      DL_ADC12_TRIGGER_MODE_AUTO_NEXT, DL_ADC12_WINDOWS_COMP_MODE_DISABLED);
  DL_ADC12_setPowerDownMode(h->Instance, DL_ADC12_POWER_DOWN_MODE_MANUAL);
  uint32_t st = c->SamplingTime ? c->SamplingTime : ADC_SAMPLETIME_DEFAULT;
  if (chan == FR_ADC_TEMP_CH && c->Channel == ADC_CHANNEL_TEMPSENSOR && st < 1600u) st = 1600u;   /* the sensor needs about 50 us */
  DL_ADC12_setSampleTime0(h->Instance, st);
  if (idx + 1u > h->fr_n) h->fr_n = (uint8_t)(idx + 1u);
  /* a sequence of n memories runs MEM0..MEM(n-1) on one trigger; one memory is a single conversion */
  DL_ADC12_initSeqSample(h->Instance, DL_ADC12_REPEAT_MODE_DISABLED, DL_ADC12_SAMPLING_SOURCE_AUTO, fr_adct_src(h),
      DL_ADC12_SEQ_START_ADDR_00, ((uint32_t)(h->fr_n - 1u) << ADC12_CTL2_ENDADD_OFS), DL_ADC12_SAMP_CONV_RES_12_BIT, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);
  DL_ADC12_enableConversions(h->Instance);
  return HAL_OK;
}
#ifdef FR_ADC_STANDIN
static HAL_StatusTypeDef adc_disc_start(ADC_HandleTypeDef *h, int irq) {   /* converts the next rank alone: a sequence of one memory; irq 0 is a polled start (no interrupt, HAL_ADC_PollForConversion takes the flag) */
  uint32_t x = adc_ix(h->Instance), r = g_disc_next[x] >= h->fr_n ? 0u : g_disc_next[x];
  adc_own(h); g_disc_next[x] = (uint8_t)r; g_disc_poll[x] = (uint8_t)!irq; h->fr_next = r;   /* GetValue returns the rank that is converting */
  DL_ADC12_disableConversions(h->Instance);
  DL_ADC12_initSeqSample(h->Instance, DL_ADC12_REPEAT_MODE_DISABLED, DL_ADC12_SAMPLING_SOURCE_AUTO, DL_ADC12_TRIG_SRC_SOFTWARE,
      (r << ADC12_CTL2_STARTADD_OFS), (r << ADC12_CTL2_ENDADD_OFS), DL_ADC12_SAMP_CONV_RES_12_BIT, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);
  DL_ADC12_clearInterruptStatus(h->Instance, 0xFFFFFFFFu);
  if (irq) { DL_ADC12_enableInterrupt(h->Instance, (uint32_t)(DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << r)); adc_irq_on(h); }
  else DL_ADC12_disableInterrupt(h->Instance, 0xFFFFFFFFu);
  DL_ADC12_enableConversions(h->Instance);
  DL_ADC12_startConversion(h->Instance);
  return HAL_OK;
}
#endif
#if defined(__MSPM0G5187__) || defined(__MSPM0G3519__) || defined(FR_ST_ADC_ROUTES)   /* with routes the other boards take the same start and wait: a finished sequence clears the enable bit, and the busy flag lags the start */
/* the busy flag lags the start by a few cycles, so a poll that reads it at once can return before the result is there: wait for the last memory's flag */
#define FR_ADC_LAST_FLAG(h) ((uint32_t)DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << ((h)->fr_n ? (h)->fr_n - 1u : 0u))
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h) { FR_INJ_GUARD(h) h->fr_next = 0;
  { HAL_StatusTypeDef ts; if (adc_trig_try(h, 0, &ts)) return ts; }
#ifdef FR_ADC_STANDIN
  if (adc_disc(h)) { g_disc_it[adc_ix(h->Instance)] = 0; return adc_disc_start(h, 0); }
#endif
  DL_ADC12_clearInterruptStatus(h->Instance, 0xFFFFFFFFu); DL_ADC12_enableConversions(h->Instance); DL_ADC12_startConversion(h->Instance); return HAL_OK; }   /* a finished single sequence clears the enable bit: set it again for every start */
#else
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h) { FR_INJ_GUARD(h) h->fr_next = 0; { HAL_StatusTypeDef ts; if (adc_trig_try(h, 0, &ts)) return ts; } DL_ADC12_startConversion(h->Instance); return HAL_OK; }
#endif
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t to) {
  uint32_t t0 = uwTick;
  if (DL_ADC12_getTriggerSource(h->Instance) == DL_ADC12_TRIG_SRC_EVENT) {      /* timer-started: wait for the next sequence, then take the flag and enable the converter for the one after */
    uint32_t lf = (uint32_t)DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << (h->fr_n ? h->fr_n - 1u : 0u);
    while (!DL_ADC12_getRawInterruptStatus(h->Instance, lf)) if (timed_out(t0, to)) return HAL_TIMEOUT;
    for (uint32_t k = 0; k < 4000u && (DL_ADC12_getStatus(h->Instance) & ADC12_STATUS_BUSY_ACTIVE); k++) { }
    DL_ADC12_clearInterruptStatus(h->Instance, lf); DL_ADC12_enableConversions(h->Instance);
    return HAL_OK;
  }
#ifdef FR_ADC_STANDIN
  if (adc_disc(h)) {                                       /* a polled discontinuous start converts one rank: wait for that rank's flag, take it, and move to the next rank */
    uint32_t x = adc_ix(h->Instance), f = (uint32_t)DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << g_disc_next[x];
    if (!g_disc_poll[x]) return HAL_ERROR;                 /* the rank was started with an interrupt (its callback ends it), or nothing was started */
    while (!DL_ADC12_getRawInterruptStatus(h->Instance, f)) if (timed_out(t0, to)) return HAL_TIMEOUT;
    DL_ADC12_clearInterruptStatus(h->Instance, f);
    g_disc_poll[x] = 0; g_disc_next[x] = (uint8_t)(g_disc_next[x] + 1u >= h->fr_n ? 0u : g_disc_next[x] + 1u);
    return HAL_OK;
  }
#endif
#if defined(__MSPM0G5187__) || defined(__MSPM0G3519__) || defined(FR_ST_ADC_ROUTES)   /* with routes the other boards take the same start and wait: a finished sequence clears the enable bit, and the busy flag lags the start */
  while (!DL_ADC12_getRawInterruptStatus(h->Instance, FR_ADC_LAST_FLAG(h))) if (timed_out(t0, to)) return HAL_TIMEOUT;
#else
#ifdef FR_SMALL
  delay_cycles(64);                                        /* the busy flag lags the start by a few cycles: a poll that reads it at once returned before the result was there (C1104, first conversion read 0) */
#endif
  while (DL_ADC12_isConversionsEnabled(h->Instance) && (DL_ADC12_getStatus(h->Instance) & ADC12_STATUS_BUSY_ACTIVE)) if (timed_out(t0, to)) return HAL_TIMEOUT;
#endif
  return HAL_OK;
}
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h) {
  uint32_t v = adc_val(h->Instance, h->fr_next);
#ifdef FR_TRACE_ADC
  { char b[48]; snprintf(b, sizeof b, "ADC value=%u rank=%u\r\n", (unsigned)v, (unsigned)h->fr_next + 1u); printf(b); }   /* the console's printf drops numbers: snprintf first */
#endif
  if (++h->fr_next >= h->fr_n) h->fr_next = 0;
  return v;
}
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *h) {
  { fr_adct_t d; if (fr_adct_decode(h, &d) > 0) { fr_adct_disarm(h, &d); DL_ADC12_stopConversion(h->Instance); DL_ADC12_disableConversions(h->Instance); return HAL_OK; } }   /* a stopped timer-started ADC takes no more events */
  DL_ADC12_stopConversion(h->Instance); DL_ADC12_enableConversions(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_ADC_Start_IT(ADC_HandleTypeDef *h) {
  FR_INJ_GUARD(h)
  h->fr_next = 0; adc_own(h);
  { HAL_StatusTypeDef ts; if (adc_trig_try(h, 1, &ts)) return ts; }
#ifdef FR_ADC_STANDIN
  if (adc_disc(h)) { g_disc_it[adc_ix(h->Instance)] = 1; return adc_disc_start(h, 1); }
#endif
  DL_ADC12_clearInterruptStatus(h->Instance, 0xFFFFFFFFu);
  DL_ADC12_enableInterrupt(h->Instance, (uint32_t)(DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << (h->fr_n ? h->fr_n - 1u : 0u)));
#if defined(__MSPM0G3519__) || (defined(FR_ST_ADC_ROUTES) && defined(ADC1_BASE))
  NVIC_EnableIRQ(h->Instance == (ADC_TypeDef *)ADC1_BASE ? ADC1_INT_IRQn : ADC0_INT_IRQn);
#else
  NVIC_EnableIRQ(ADC0_INT_IRQn);
#endif
#if defined(__MSPM0G5187__) || defined(__MSPM0G3519__) || defined(FR_ST_ADC_ROUTES)   /* with routes the other boards take the same start and wait: a finished sequence clears the enable bit, and the busy flag lags the start */
  DL_ADC12_enableConversions(h->Instance);              /* a finished single sequence clears the enable bit: set it again for every start */
#endif
  DL_ADC12_startConversion(h->Instance); return HAL_OK;
}
HAL_StatusTypeDef HAL_ADC_Stop_IT(ADC_HandleTypeDef *h) { DL_ADC12_disableInterrupt(h->Instance, 0xFFFFFFFFu); return HAL_ADC_Stop(h); }
/* DMA form: the interrupt copies the n results when the last memory is loaded, then calls ConvCplt; one pass per Start_DMA */
HAL_StatusTypeDef HAL_ADC_Start_DMA(ADC_HandleTypeDef *h, uint32_t *buf, uint32_t n) { if (!buf || !n || n > h->fr_n) return HAL_ERROR; /* one pass gives one result per rank: more than that would be a completion with the rest of the buffer untouched */ h->fr_dst = (uint16_t *)buf; h->fr_dst_n = n;
#ifdef FR_ADC_STANDIN
  if (adc_disc(h)) { uint32_t x = adc_ix(h->Instance); g_disc_next[x] = 0; g_disc_it[x] = 0; return adc_disc_start(h, 1); }   /* discontinuous: this converts the first rank, each HAL_ADC_Start the next, and the transfer completes after the last */
#endif
  return HAL_ADC_Start_IT(h); }
HAL_StatusTypeDef HAL_ADC_Stop_DMA(ADC_HandleTypeDef *h) { h->fr_dst = 0; return HAL_ADC_Stop_IT(h); }
#if !defined(FR_SMALL) || defined(FR_WANT_ADC_IRQ)
static void adc_irq(ADC12_Regs *a) {
  uint32_t x = adc_ix((const ADC_TypeDef *)a);
  ADC_HandleTypeDef *h = g_adc_h[x];
  uint32_t st = DL_ADC12_getRawInterruptStatus(a, 0xFFFFFFFFu);
  DL_ADC12_clearInterruptStatus(a, st);
  if (DL_ADC12_getTriggerSource(a) == DL_ADC12_TRIG_SRC_EVENT) DL_ADC12_enableConversions(a);   /* a finished timer-started sequence clears the enable bit: ready for the next event */
  FR_INJ_IRQ(a, st)
  if (!h) return;
#ifdef FR_ADC_STANDIN
  if (adc_disc(h)) {                                          /* one rank done */
    uint32_t r = g_disc_next[x]; int dma = h->fr_dst != 0;
    if (dma && r < h->fr_dst_n) adc_store(h, r, adc_val(a, r));
    g_disc_next[x] = (uint8_t)(r + 1u);
    if (g_disc_next[x] >= h->fr_n) g_disc_next[x] = 0;
    if (!dma) { if (g_disc_it[x]) HAL_ADC_ConvCpltCallback(h); }          /* an interrupt start: each conversion is an end of conversion; with a spent DMA transfer there is no callback */
    else if (g_disc_next[x] == 0) {                                          /* the DMA transfer is complete after the last rank; a circular one (ST's DMA_CIRCULAR) starts over */
      if (!(h->DMA_Handle && ((DMA_HandleTypeDef *)h->DMA_Handle)->Init.Mode == DMA_CIRCULAR)) h->fr_dst = 0;
      HAL_ADC_ConvCpltCallback(h);
    }
    return;
  }
#endif
  if (h->fr_dst) { for (uint32_t i = 0; i < h->fr_dst_n && i < h->fr_n; i++) adc_store(h, i, adc_val(a, i)); h->fr_dst = 0; }
  HAL_ADC_ConvCpltCallback(h);
}
void ADC0_IRQHandler(void) { adc_irq(ADC0); }
#if defined(__MSPM0G3519__) || (defined(FR_ST_ADC_ROUTES) && defined(ADC1_BASE))
void ADC1_IRQHandler(void) { adc_irq((ADC12_Regs *)ADC1_BASE); }
#endif
#endif
#endif /* __MSPM0G5187__ */

/* ================= TIM ================= */
/* One handle per chip timer, for the interrupt vectors. The chip's timers count down from LOAD to zero; ST's count up from zero to ARR.
   Interrupts and callbacks fire once per period either way; __HAL_TIM_GET_COUNTER returns period - CTR so it reads like ST's up-counter. */
#ifdef FR_ST_TIM_ROUTES
/* The pin map gave each ST timer of the project its own chip timer (st_pinmap.h, fr_st_tim_routes): the handle slot, interrupt, compare channel and pin follow the route. */
static const fr_st_tim_route_t *tim_rt(const TIM_TypeDef *t) { for (const fr_st_tim_route_t *r = fr_st_tim_routes; r->base; r++) if (r->base == (uint32_t)(uintptr_t)t) return r; return 0; }
static TIM_HandleTypeDef *g_tim[sizeof fr_st_tim_routes / sizeof fr_st_tim_routes[0]];
static int tim_idx(TIM_TypeDef *t) { const fr_st_tim_route_t *r = tim_rt(t); return r ? (int)(r - fr_st_tim_routes) : -1; }
static IRQn_Type tim_irq(TIM_TypeDef *t) { const fr_st_tim_route_t *r = tim_rt(t); return r ? (IRQn_Type)r->irq : TIMG0_INT_IRQn; }
static uint32_t tim_cc(TIM_HandleTypeDef *h, uint32_t ch) { const fr_st_tim_route_t *r = tim_rt(h->Instance); uint32_t n = ch >> 2; return (r && n < 4u && r->cc[n] != 0xFFu) ? r->cc[n] : n; }   /* the chip compare channel of ST channel ch */
static uint32_t tim_st_ch(TIM_HandleTypeDef *h, uint32_t cc) { const fr_st_tim_route_t *r = tim_rt(h->Instance); for (uint32_t n = 0; r && n < 4u; n++) if (r->cc[n] == cc) return 1u << n; return 1u << cc; }   /* HAL_TIM_ACTIVE_CHANNEL_n of chip channel cc */
static uint32_t tim_ccev(TIM_HandleTypeDef *h, uint32_t n) {   /* the chip's events of ST compare channel n (0 to 3) */
  static const uint32_t ev[4] = { DL_TIMER_INTERRUPT_CC0_DN_EVENT | DL_TIMER_INTERRUPT_CC0_UP_EVENT, DL_TIMER_INTERRUPT_CC1_DN_EVENT | DL_TIMER_INTERRUPT_CC1_UP_EVENT,
                                  DL_TIMER_INTERRUPT_CC2_DN_EVENT | DL_TIMER_INTERRUPT_CC2_UP_EVENT, DL_TIMER_INTERRUPT_CC3_DN_EVENT | DL_TIMER_INTERRUPT_CC3_UP_EVENT };
  return ev[tim_cc(h, n << 2) & 3u];
}
#define FR_TIM_FOUR_CC(t) ((t) == TIMA0 || (uint32_t)(uintptr_t)(t) == FR_TIM_FOUR_CC_EXTRA)
#ifdef TIMG14_BASE
#define FR_TIM_FOUR_CC_EXTRA TIMG14_BASE
#else
#define FR_TIM_FOUR_CC_EXTRA 0u
#endif
#else
static TIM_HandleTypeDef *g_tim[4];
static int tim_idx(TIM_TypeDef *t) { return t == TIMG0 ? 0 : t == TIMG6 ? 1 : t == TIMG7 ? 2 : t == TIMA0 ? 3 : -1; }
static IRQn_Type tim_irq(TIM_TypeDef *t) { return t == TIMG0 ? TIMG0_INT_IRQn : t == TIMG6 ? TIMG6_INT_IRQn : t == TIMG7 ? TIMG7_INT_IRQn : TIMA0_INT_IRQn; }
#define tim_cc(h, ch) ((ch) >> 2)
#define FR_TIM_FOUR_CC(t) ((t) == TIMA0)
#endif
static void tim_clock(TIM_HandleTypeDef *h) {
  /* ST: counter clock = bus / (PSC + 1), PSC up to 65535. Here an 8-bit prescaler (1 to 256) times a divider (1 to 8): 2048 at most.
     When the chip's timer clock differs from the one ST's arithmetic assumed (fr_clk_tim_scale), the counts are scaled so the time stays ST's
     (default policy; CLOCKS.md). h->Init keeps ST's numbers, h->fr_period is the chip's period. */
  uint32_t P1 = h->Init.Prescaler + 1u, div, d8 = 1u, num, den;
  h->fr_period = h->Init.Period;
  fr_clk_tim_scale(h->Instance, &num, &den);
  if (num != den) fr_clk_tim_counts(num, den, &P1, &h->fr_period, h->Init.Period);
  div = P1;
  if (div > 2048u) {                                       /* fold the excess into the period: same total counts, coarser steps */
    uint64_t total = (uint64_t)div * (h->fr_period + 1u);
    h->fr_period = (uint32_t)(total / 2048u) - 1u; div = 2048u; P1 = 2048u;
  }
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
  if (!h || tim_idx(h->Instance) < 0) return HAL_ERROR;
  tim_power(h); HAL_TIM_Base_MspInit(h);
  tim_clock(h);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = h->fr_period, .startTimer = DL_TIMER_STOP };   /* load = ARR: same N+1 counts */
  DL_Timer_initTimerMode(h->Instance, &tc);
  DL_Timer_enableClock(h->Instance);
  h->State = 1;
  return HAL_OK;
}
#ifdef FR_WANT_BRK                                   /* a DeInit is ST's timer reset: it clears the break state and the lock (stm32_hal_timex.inc) */
static void fr_brk_reset(TIM_HandleTypeDef *h);
#define FR_BRK_RESET(h) fr_brk_reset(h);
#else
#define FR_BRK_RESET(h)
#endif
HAL_StatusTypeDef HAL_TIM_Base_DeInit(TIM_HandleTypeDef *h) { FR_BRK_RESET(h) DL_Timer_stopCounter(h->Instance); DL_Timer_disableClock(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *h) { DL_Timer_startCounter(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *h) {
  DL_Timer_clearInterruptStatus(h->Instance, DL_TIMER_INTERRUPT_ZERO_EVENT);
  DL_Timer_enableInterrupt(h->Instance, DL_TIMER_INTERRUPT_ZERO_EVENT);
  NVIC_EnableIRQ(tim_irq(h->Instance));
  DL_Timer_startCounter(h->Instance); return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Base_Stop(TIM_HandleTypeDef *h) { DL_Timer_stopCounter(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef *h) { DL_Timer_disableInterrupt(h->Instance, DL_TIMER_INTERRUPT_ZERO_EVENT); DL_Timer_stopCounter(h->Instance); return HAL_OK; }
#ifdef FR_PB_SCRIPT_LL
void fr_ll_tick_cb(TIM_HandleTypeDef *h);
__weak void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { fr_ll_tick_cb(h); }   /* the scripted button press of an LL program (stm32_ll_adc_g5187.inc) */
#else
__weak void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; }
#endif
__weak void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_OC_DelayElapsedCallback(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_PWM_PulseFinishedCallback(TIM_HandleTypeDef *h) { (void)h; }
void HAL_TIM_IRQHandler(TIM_HandleTypeDef *h) { (void)h; }        /* ST's _it.c calls this; the shim's own vectors do the work */
#ifdef FR_SMALL
int fr_lptim_vector(GPTIMER_Regs *t);        /* stm32_hal_lptim.inc */
#endif
/* Encoder mode (stm32_hal_enc.inc, built when the program calls it): the vector also answers the load event of an encoder timer, and a counter write stops and restarts it. Empty otherwise. */
#ifdef FR_WANT_ENC
static int fr_enc_is(TIM_TypeDef *t);
static void fr_enc_set(TIM_HandleTypeDef *h, uint32_t v);
#define FR_ENC_VEC_CASES case DL_TIMER_IIDX_LOAD: if (h && fr_enc_is(t)) HAL_TIM_PeriodElapsedCallback(h); return;
#define FR_ENC_SET_HOOK(h, v) if (fr_enc_is((h)->Instance)) { fr_enc_set((h), (v)); return; }
#else
#define FR_ENC_VEC_CASES
#define FR_ENC_SET_HOOK(h, v)
#endif
/* Break and off-state (stm32_hal_timex.inc, built when the program calls it): the vector answers the fault event, and a channel's configuration is checked against the software lock and given its idle value. Empty otherwise. */
#ifdef FR_WANT_BRK
static void fr_brk_irq(TIM_HandleTypeDef *h);
static HAL_StatusTypeDef fr_brk_oc(TIM_HandleTypeDef *h, uint32_t ch, const TIM_OC_InitTypeDef *oc);
static void fr_brk_after(TIM_HandleTypeDef *h, uint32_t ch);
#define FR_BRK_VEC_CASES case DL_TIMER_IIDX_FAULT: if (h) fr_brk_irq(h); return;
#define FR_BRK_OC_HOOK(h, oc, ch) { HAL_StatusTypeDef s_ = fr_brk_oc((h), (ch), (oc)); if (s_ != HAL_OK) return s_; }
#define FR_BRK_OC_AFTER(h, ch) fr_brk_after((h), (ch));
#else
#define FR_BRK_VEC_CASES
#define FR_BRK_OC_HOOK(h, oc, ch)
#define FR_BRK_OC_AFTER(h, ch)
#endif
static void tim_vector(TIM_TypeDef *t) {
#ifdef FR_SMALL
  if (fr_lptim_vector(t)) return;            /* the timer is ST's LPTIM1 */
#endif
  TIM_HandleTypeDef *h = g_tim[tim_idx(t)];
  uint32_t ch = 0;
  switch (DL_Timer_getPendingInterrupt(t)) {
    case DL_TIMER_IIDX_ZERO: if (h) HAL_TIM_PeriodElapsedCallback(h); return;
#ifdef FR_ST_TIM_ROUTES
    case DL_TIMER_IIDX_CC0_DN: case DL_TIMER_IIDX_CC0_UP: ch = h ? tim_st_ch(h, 0) : 1; break;
    case DL_TIMER_IIDX_CC1_DN: case DL_TIMER_IIDX_CC1_UP: ch = h ? tim_st_ch(h, 1) : 2; break;
    case DL_TIMER_IIDX_CC2_DN: case DL_TIMER_IIDX_CC2_UP: ch = h ? tim_st_ch(h, 2) : 4; break;
    case DL_TIMER_IIDX_CC3_DN: case DL_TIMER_IIDX_CC3_UP: ch = h ? tim_st_ch(h, 3) : 8; break;
#else
    case DL_TIMER_IIDX_CC0_DN: case DL_TIMER_IIDX_CC0_UP: ch = 1; break;
    case DL_TIMER_IIDX_CC1_DN: case DL_TIMER_IIDX_CC1_UP: ch = 2; break;
#endif
    FR_ENC_VEC_CASES
    FR_BRK_VEC_CASES
    default: return;
  }
  if (!h) return;
  h->Channel = (HAL_TIM_ActiveChannel)ch;
  if (h->fr_ic) HAL_TIM_IC_CaptureCallback(h); else HAL_TIM_PWM_PulseFinishedCallback(h);
  h->Channel = HAL_TIM_ACTIVE_CHANNEL_CLEARED;
}
#if !defined(FR_SMALL) || defined(FR_WANT_TIM)
void TIMG0_IRQHandler(void) { tim_vector(TIMG0); }
void TIMG6_IRQHandler(void) { tim_vector(TIMG6); }
#ifndef FR_TIMG6_TIMG7_ONE_VECTOR      /* C1104: TIMG6 and TIMG7 are both TIMA0 (fr_small.h) */
void TIMG7_IRQHandler(void) { tim_vector(TIMG7); }
void TIMA0_IRQHandler(void) { tim_vector(TIMA0); }
#endif
#ifdef FR_ST_TIM_ROUTES
#define FR_TIM_VEC(n) void n##_IRQHandler(void) { tim_vector((TIM_TypeDef *)n##_BASE); }
FR_ST_TIM_VECTORS(FR_TIM_VEC)       /* the chip timers a route took that the handlers above do not cover */
#endif
#endif
uint32_t fr_tim_get_counter(TIM_HandleTypeDef *h) { return fr_cnt_s(h->Init.Period, h->fr_period, h->fr_period - DL_Timer_getTimerCount(h->Instance)); }
void fr_tim_set_counter(TIM_HandleTypeDef *h, uint32_t v) { FR_ENC_SET_HOOK(h, v) v = fr_cnt_c(h->Init.Period, h->fr_period, v); DL_Timer_setTimerCount(h->Instance, v >= h->fr_period ? 0u : h->fr_period - v); }
void fr_tim_set_autoreload(TIM_HandleTypeDef *h, uint32_t v) { h->Init.Period = v; tim_clock(h); DL_Timer_setLoadValue(h->Instance, h->fr_period); }
void fr_tim_set_prescaler(TIM_HandleTypeDef *h, uint32_t v) { h->Init.Prescaler = v; tim_clock(h); }
void fr_tim_enable_it(TIM_HandleTypeDef *h, uint32_t it, int on) {
  uint32_t m = 0;
  if (it & TIM_IT_UPDATE) m |= DL_TIMER_INTERRUPT_ZERO_EVENT;
#ifdef FR_ST_TIM_ROUTES
  if (it & TIM_IT_CC1) m |= tim_ccev(h, 0); if (it & TIM_IT_CC2) m |= tim_ccev(h, 1); if (it & TIM_IT_CC3) m |= tim_ccev(h, 2); if (it & TIM_IT_CC4) m |= tim_ccev(h, 3);
#else
  if (it & TIM_IT_CC1) m |= DL_TIMER_INTERRUPT_CC0_DN_EVENT | DL_TIMER_INTERRUPT_CC0_UP_EVENT;
  if (it & TIM_IT_CC2) m |= DL_TIMER_INTERRUPT_CC1_DN_EVENT | DL_TIMER_INTERRUPT_CC1_UP_EVENT;
#endif
  if (on) { DL_Timer_enableInterrupt(h->Instance, m); NVIC_EnableIRQ(tim_irq(h->Instance)); } else DL_Timer_disableInterrupt(h->Instance, m);
}
uint32_t fr_tim_get_flag(TIM_HandleTypeDef *h, uint32_t f) {
  uint32_t m = 0;
  if (f & TIM_FLAG_UPDATE) m |= DL_TIMER_INTERRUPT_ZERO_EVENT;
#ifdef FR_ST_TIM_ROUTES
  if (f & TIM_FLAG_CC1) m |= tim_ccev(h, 0); if (f & TIM_FLAG_CC2) m |= tim_ccev(h, 1); if (f & TIM_FLAG_CC3) m |= tim_ccev(h, 2); if (f & TIM_FLAG_CC4) m |= tim_ccev(h, 3);
#else
  if (f & TIM_FLAG_CC1) m |= DL_TIMER_INTERRUPT_CC0_DN_EVENT | DL_TIMER_INTERRUPT_CC0_UP_EVENT;
  if (f & TIM_FLAG_CC2) m |= DL_TIMER_INTERRUPT_CC1_DN_EVENT | DL_TIMER_INTERRUPT_CC1_UP_EVENT;
#endif
  return DL_Timer_getRawInterruptStatus(h->Instance, m) ? 1u : 0u;
}
void fr_tim_clear_flag(TIM_HandleTypeDef *h, uint32_t f) {
  uint32_t m = 0;
  if (f & TIM_FLAG_UPDATE) m |= DL_TIMER_INTERRUPT_ZERO_EVENT;
#ifdef FR_ST_TIM_ROUTES
  if (f & TIM_FLAG_CC1) m |= tim_ccev(h, 0); if (f & TIM_FLAG_CC2) m |= tim_ccev(h, 1); if (f & TIM_FLAG_CC3) m |= tim_ccev(h, 2); if (f & TIM_FLAG_CC4) m |= tim_ccev(h, 3);
#else
  if (f & TIM_FLAG_CC1) m |= DL_TIMER_INTERRUPT_CC0_DN_EVENT | DL_TIMER_INTERRUPT_CC0_UP_EVENT;
  if (f & TIM_FLAG_CC2) m |= DL_TIMER_INTERRUPT_CC1_DN_EVENT | DL_TIMER_INTERRUPT_CC1_UP_EVENT;
#endif
  DL_Timer_clearInterruptStatus(h->Instance, m);
}

/* PWM: edge-aligned, down-counting; the pin is high while the counter is above the compare value */
HAL_StatusTypeDef HAL_TIM_PWM_Init(TIM_HandleTypeDef *h) {
  if (tim_idx(h->Instance) < 0) return HAL_ERROR;
  tim_power(h); HAL_TIM_PWM_MspInit(h);
  tim_clock(h);
  DL_Timer_PWMConfig pc = { .period = h->fr_period, .pwmMode = DL_TIMER_PWM_MODE_EDGE_ALIGN, .isTimerWithFourCC = FR_TIM_FOUR_CC(h->Instance), .startTimer = DL_TIMER_STOP };
  DL_Timer_initPWMMode(h->Instance, &pc);
  h->fr_pwm = 1;
  DL_Timer_enableClock(h->Instance);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_PWM_DeInit(TIM_HandleTypeDef *h) { return HAL_TIM_Base_DeInit(h); }
HAL_StatusTypeDef HAL_TIM_OC_Init(TIM_HandleTypeDef *h) { return HAL_TIM_PWM_Init(h); }
HAL_StatusTypeDef HAL_TIM_PWM_ConfigChannel(TIM_HandleTypeDef *h, TIM_OC_InitTypeDef *oc, uint32_t ch) {
  uint32_t idx = tim_cc(h, ch);
  FR_BRK_OC_HOOK(h, oc, ch)
  if (idx == 0) DL_Timer_setCounterControl(h->Instance, DL_TIMER_CZC_CCCTL0_ZCOND, DL_TIMER_CAC_CCCTL0_ACOND, DL_TIMER_CLC_CCCTL0_LCOND);
  DL_Timer_setCaptureCompareOutCtl(h->Instance, DL_TIMER_CC_OCTL_INIT_VAL_LOW,
      oc->OCPolarity ? DL_TIMER_CC_OCTL_INV_OUT_ENABLED : DL_TIMER_CC_OCTL_INV_OUT_DISABLED, DL_TIMER_CC_OCTL_SRC_FUNCVAL, idx);
  DL_Timer_setCaptCompUpdateMethod(h->Instance, DL_TIMER_CC_UPDATE_METHOD_IMMEDIATE, idx);
  { uint32_t n = ch >> 2, b = 1u << (n & 7u);          /* kept for the timer trigger (OCxREF edge) and the complementary output */
    h->fr_pwm2 = (uint8_t)(oc->OCMode == TIM_OCMODE_PWM2 ? (h->fr_pwm2 | b) : (h->fr_pwm2 & ~b));
    h->fr_ocn_low = (uint8_t)(oc->OCNPolarity == TIM_OCNPOLARITY_LOW ? (h->fr_ocn_low | b) : (h->fr_ocn_low & ~b)); }
  fr_tim_set_compare(h, ch, oc->Pulse);
  FR_BRK_OC_AFTER(h, ch)
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_OC_ConfigChannel(TIM_HandleTypeDef *h, TIM_OC_InitTypeDef *oc, uint32_t ch) { return HAL_TIM_PWM_ConfigChannel(h, oc, ch); }
void fr_tim_set_compare(TIM_HandleTypeDef *h, uint32_t ch, uint32_t pulse) {
  pulse = fr_cnt_c(h->Init.Period, h->fr_period, pulse);
  uint32_t cc = pulse >= h->fr_period ? 0u : h->fr_period - pulse;
  DL_Timer_setCaptureCompareValue(h->Instance, cc, (DL_TIMER_CC_INDEX)tim_cc(h, ch));
}
uint32_t fr_tim_get_compare(TIM_HandleTypeDef *h, uint32_t ch) {
  uint32_t cc = DL_Timer_getCaptureCompareValue(h->Instance, (DL_TIMER_CC_INDEX)tim_cc(h, ch));
  return fr_cnt_s(h->Init.Period, h->fr_period, h->fr_period - cc);
}
#if defined(FR_ST_TIM_ROUTES) || defined(FR_ST_ADC_ROUTES)
static GPIO_Regs *fr_route_gpio(uint32_t code) {   /* a route's pin code: port letter times 32 plus the pin number (the pin map redefines GPIOC, so the base address is used) */
#ifdef GPIOC_BASE
  if (code >= 64u) return (GPIO_Regs *)GPIOC_BASE;
#endif
  return code >= 32u ? (GPIO_Regs *)GPIOB_BASE : (GPIO_Regs *)GPIOA_BASE;
}
#endif
static void tim_pwm_pin(TIM_HandleTypeDef *h, uint32_t ch) {
#ifdef FR_ST_TIM_ROUTES
  const fr_st_tim_route_t *r = tim_rt(h->Instance); uint32_t n = ch >> 2;
  if (!r || n > 3u || r->cm[n] == 0xFFu) return;           /* a channel the pin map gave no pin: the timer runs, no pad follows */
  DL_GPIO_initPeripheralOutputFunction(r->cm[n], r->pf[n]);
  DL_GPIO_enableOutput(fr_route_gpio(r->pin[n]), 1u << (r->pin[n] & 31u));
  IOMUX->SECCFG.PINCM[r->cm[n]] |= IOMUX_PINCM_INENA_ENABLE;   /* the pad's own level can be read back (GPIO data in) */
  DL_Timer_setCCPDirection(h->Instance, DL_Timer_getCCPDirection(h->Instance) | (1u << r->cc[n]));   /* the register is written whole: keep the other channels */
  return;
#elif defined(IOMUX_PINCM59_PF_TIMG7_CCP0)
  if (h->Instance != TIMG7) return;                        /* the layer routes the pins of TIMG7 only */
  if (ch == TIM_CHANNEL_2) { DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM60, IOMUX_PINCM60_PF_TIMG7_CCP1); DL_GPIO_enableOutput(GPIOA, 1u << 27); IOMUX->SECCFG.PINCM[59] |= IOMUX_PINCM_INENA_ENABLE; DL_Timer_setCCPDirection(h->Instance, DL_TIMER_CC1_OUTPUT); }
  else if (ch == TIM_CHANNEL_1) { DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM59, IOMUX_PINCM59_PF_TIMG7_CCP0); DL_GPIO_enableOutput(GPIOA, 1u << 26); IOMUX->SECCFG.PINCM[58] |= IOMUX_PINCM_INENA_ENABLE; DL_Timer_setCCPDirection(h->Instance, DL_TIMER_CC0_OUTPUT); }
#else
  (void)h; (void)ch;
#endif
}
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *h, uint32_t ch) { tim_pwm_pin(h, ch); DL_Timer_startCounter(h->Instance); return HAL_OK; }
/* the interrupt of ST channel ch (TIM_CHANNEL_1 to _4); 0 when the chip timer has no such compare channel */
static uint32_t tim_ch_it(TIM_HandleTypeDef *h, uint32_t ch) { uint32_t n = ch >> 2; return (ch & 3u) == 0u && n < (FR_TIM_FOUR_CC(h->Instance) ? 4u : 2u) ? (TIM_IT_CC1 << n) : 0u; }
HAL_StatusTypeDef HAL_TIM_PWM_Start_IT(TIM_HandleTypeDef *h, uint32_t ch) { uint32_t it = tim_ch_it(h, ch); if (!it) return HAL_ERROR; fr_tim_enable_it(h, it, 1); return HAL_TIM_PWM_Start(h, ch); }
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *h, uint32_t ch) { (void)ch; DL_Timer_stopCounter(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_PWM_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch) { uint32_t it = tim_ch_it(h, ch); if (!it) return HAL_ERROR; fr_tim_enable_it(h, it, 0); return HAL_TIM_PWM_Stop(h, ch); }
HAL_StatusTypeDef HAL_TIM_OC_Start_IT(TIM_HandleTypeDef *h, uint32_t ch) { return HAL_TIM_PWM_Start_IT(h, ch); }
HAL_StatusTypeDef HAL_TIM_OC_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch) { return HAL_TIM_PWM_Stop_IT(h, ch); }

/* input capture: the counter free-runs; a capture of CCx holds the counter value at the edge (down-counting values, see above) */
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
  uint32_t idx = tim_cc(h, ch);                              /* the route's compare channel (the pad's capture input) */
  DL_Timer_setCaptureCompareInput(h->Instance, ic->ICPolarity == TIM_ICPOLARITY_FALLING ? DL_TIMER_CC_INPUT_INV_INVERT : DL_TIMER_CC_INPUT_INV_NOINVERT, DL_TIMER_CC_IN_SEL_CCPX, (DL_TIMER_CC_INDEX)idx);
  if (idx != 0u) DL_Timer_setCaptureCompareCtl(h->Instance, DL_TIMER_CC_MODE_CAPTURE, DL_TIMER_CC_ZCOND_NONE | DL_TIMER_CC_ACOND_TIMCLK | DL_TIMER_CC_LCOND_NONE | DL_TIMER_CAPTURE_EDGE_DETECTION_MODE_RISING, (DL_TIMER_CC_INDEX)idx);   /* IC_Init set channel 0 up as the capture; another channel gets the same edge-time capture */
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_IC_Start(TIM_HandleTypeDef *h, uint32_t ch) {
#ifdef FR_ST_TIM_ROUTES
  { const fr_st_tim_route_t *r = tim_rt(h->Instance); uint32_t n = ch >> 2; if (r && n < 4u && r->cm[n] != 0xFFu) DL_GPIO_initPeripheralInputFunction(r->cm[n], r->pf[n]); }
#elif defined(IOMUX_PINCM59_PF_TIMG7_CCP0)
  if (h->Instance == TIMG7 && ch == TIM_CHANNEL_1) DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM59, IOMUX_PINCM59_PF_TIMG7_CCP0);
#endif
  (void)ch; DL_Timer_startCounter(h->Instance); return HAL_OK;
}
/* ST measures the LSI by capturing it on a timer (TIM16 channel 1 with HAL_TIMEx_TISelection(TIM_TIM16_TI1_LSI)) and waits for two captures. No MSPM0 timer can take LFCLK as a capture input,
   so with that selection the layer counts LFCLK against SYSOSC with the frequency clock counter and hands the callback two capture values whose difference is what a timer counting
   at SystemCoreClock would have counted over the 8 LSI edges (ST sets the divide-by-8 prescaler): ST's frequency arithmetic then gets the measured LSI. The callbacks run inside this call. */
static HAL_StatusTypeDef ic_lsi_start(TIM_HandleTypeDef *h) {
  uint32_t lsi = fr_clk_measure_lfclk_hz();
  uint32_t per = (uint32_t)(((uint64_t)SystemCoreClock * 8u + lsi / 2u) / (lsi ? lsi : 32768u));
  if (per == 0u || per > 0xFFFFu) return HAL_ERROR;                       /* ST's own arithmetic is 16-bit */
  h->fr_cap[0] = 0x1000u; h->fr_cap[1] = (uint16_t)(0x1000u + per); h->fr_cap_n = 0;
  for (int k = 0; k < 2; k++) { h->fr_cap_n = (uint8_t)k; HAL_TIM_IC_CaptureCallback(h); }
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *h, uint32_t ch) { if (h->fr_ti_lsi) return ic_lsi_start(h); uint32_t it = tim_ch_it(h, ch); if (!it) return HAL_ERROR; fr_tim_enable_it(h, it, 1); return HAL_TIM_IC_Start(h, ch); }
HAL_StatusTypeDef HAL_TIM_IC_Stop(TIM_HandleTypeDef *h, uint32_t ch) { (void)ch; DL_Timer_stopCounter(h->Instance); return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_IC_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch) { uint32_t it = tim_ch_it(h, ch); if (!it) return HAL_ERROR; fr_tim_enable_it(h, it, 0); return HAL_TIM_IC_Stop(h, ch); }
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *h, uint32_t ch) { if (h->fr_ti_lsi) return h->fr_cap[h->fr_cap_n & 1u]; return fr_cnt_s(h->Init.Period, h->fr_period, h->fr_period - DL_Timer_getCaptureCompareValue(h->Instance, (DL_TIMER_CC_INDEX)tim_cc(h, ch))); }

#include "stm32_hal_timex.inc"   /* the trigger output, dead time and break, the complementary output (the MSPM33 has its own, stm32_hal_extra.c) */
#ifdef FR_WANT_ENC
#include "stm32_hal_enc.inc"   /* encoder mode on the quadrature timers (only when the program calls it) */
#endif

/* ================= flash ================= */
static uint32_t g_flash_err;
HAL_StatusTypeDef HAL_FLASH_Unlock(void) { return HAL_OK; }          /* DriverLib unprotects the sector it is about to change */
HAL_StatusTypeDef HAL_FLASH_Lock(void) { return HAL_OK; }
uint32_t HAL_FLASH_GetError(void) { return g_flash_err; }
#ifdef FR_SMALL
/* DriverLib runs the flash command from RAM (.TI.ramfunc, copied from flash at start-up and linked just below the stack). A stack that grew past its size on the small boards
   overwrote that copy, and the next erase then hard-faulted inside it (C1104, 2026-12-08: the stack held 256 bytes, the self-test's deepest call chain needed about 376).
   Before a flash command the RAM copy is compared with its load image; a damaged copy returns HAL_ERROR (g_flash_err 7) instead of jumping into it. __binit__ is the
   linker's copy table: a word with the record count in its top half and the record size (12) in its bottom half, then {load address, run address, size} per record. */
extern const uint32_t __binit__[] __attribute__((weak));
static int fr_ramfunc_intact(void) {
  if (!__binit__) return 1;
  uint32_t n = __binit__[0] >> 16;
  if ((__binit__[0] & 0xFFFFu) != 12u || n > 4u) return 1;                /* a table layout this check does not know: do not block */
  for (uint32_t r = 0; r < n; r++) {
    const uint8_t *ld = (const uint8_t *)__binit__[1 + 3 * r], *run = (const uint8_t *)__binit__[2 + 3 * r]; uint32_t sz = __binit__[3 + 3 * r];
    for (uint32_t i = 0; i < sz; i++) if (ld[i] != run[i]) return 0;
  }
  return 1;
}
#endif
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *pageError) {
  g_flash_err = 0;                                                      /* ST clears its error code at the start of each operation */
#ifdef FR_SMALL
  if (!fr_ramfunc_intact()) { g_flash_err = 7; if (pageError) *pageError = 0; return HAL_ERROR; }       /* the RAM copy of DriverLib's flash routine was overwritten (stack overflow) */
#endif
  if (!e || e->TypeErase != FLASH_TYPEERASE_PAGES) { g_flash_err = 4; if (pageError) *pageError = 0; return HAL_ERROR; }    /* a mass erase would erase the running program: refused */
  for (uint32_t p = 0; p < e->NbPages; p++) {
    uint64_t a64 = (uint64_t)FLASH_BASE + ((uint64_t)e->Page + p) * FLASH_PAGE_SIZE;      /* 64-bit: a huge page number must not wrap into range */
    if (a64 < FR_FLASH_PHYS_BASE || a64 + FLASH_PAGE_SIZE > FR_FLASH_CHIP_END || (a64 & (FLASH_PAGE_SIZE - 1u))) { g_flash_err = 5; if (pageError) *pageError = e->Page + p; return HAL_ERROR; }   /* not main flash (an ST address such as 0x08008000 lands here) */
    uint32_t a = (uint32_t)a64;
    DL_FlashCTL_executeClearStatus(FLASHCTL);
    DL_FlashCTL_unprotectSector(FLASHCTL, a, DL_FLASHCTL_REGION_SELECT_MAIN);
#ifdef FR_SMALL
    uint32_t pm = __get_PRIMASK(); __disable_irq();          /* an interrupt vector fetched from flash while the flash erases hard-faults the small chips (C1104, 2026-12-08) */
    uint32_t est = DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, a, DL_FLASHCTL_COMMAND_SIZE_SECTOR); __set_PRIMASK(pm);
    if (est != DL_FLASHCTL_COMMAND_STATUS_PASSED) {
#else
    if (DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, a, DL_FLASHCTL_COMMAND_SIZE_SECTOR) != DL_FLASHCTL_COMMAND_STATUS_PASSED) {
#endif
      g_flash_err = 1; if (pageError) *pageError = e->Page + p; return HAL_ERROR; }
  }
  if (pageError) *pageError = 0xFFFFFFFFu;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t addr, uint64_t data) {
  (void)type; g_flash_err = 0;
  if (addr & 7u) { g_flash_err = 2; return HAL_ERROR; }                 /* 64-bit alignment, as on ST's G0 and L4 */
  if (addr < FR_FLASH_PHYS_BASE || addr > FR_FLASH_CHIP_END - 8u) { g_flash_err = 5; return HAL_ERROR; }       /* the whole doubleword must be inside main flash */
#ifdef FR_SMALL
  if (!fr_ramfunc_intact()) { g_flash_err = 7; return HAL_ERROR; }
#endif
  uint32_t w[2] = { (uint32_t)data, (uint32_t)(data >> 32) };
  { volatile uint32_t *cur = (volatile uint32_t *)addr;                  /* ST sets its programming-error flag for a doubleword that is not erased; here the hardware would program it, and the next read of the word ended the program in the default handler
                                                                          (flash ECC double-error NMI is the likely cause; not read) */
    if (cur[0] != 0xFFFFFFFFu || cur[1] != 0xFFFFFFFFu) { g_flash_err = 6; return HAL_ERROR; } }
  DL_FlashCTL_executeClearStatus(FLASHCTL);
  DL_FlashCTL_unprotectSector(FLASHCTL, addr, DL_FLASHCTL_REGION_SELECT_MAIN);
#ifdef FR_SMALL
  uint32_t pm = __get_PRIMASK(); __disable_irq();
  uint32_t pst = DL_FlashCTL_programMemoryFromRAM64(FLASHCTL, addr, w); __set_PRIMASK(pm);     /* L1306 and C1104 have no ECC generator: the plain 64-bit program */
  if (pst != DL_FLASHCTL_COMMAND_STATUS_PASSED) { g_flash_err = 3; return HAL_ERROR; }
#else
  if (DL_FlashCTL_programMemoryFromRAM64WithECCGenerated(FLASHCTL, addr, w) != DL_FLASHCTL_COMMAND_STATUS_PASSED) { g_flash_err = 3; return HAL_ERROR; }
#endif
  return HAL_OK;
}

/* ================= IWDG on WWDT0 ================= */
uint8_t fr_iwdg_on;                    /* 1 once HAL_IWDG_Init has started the watchdog (the scripted button press reads it) */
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
  DL_WWDT_reset(WWDT0); DL_WWDT_enablePower(WWDT0); delay_cycles(FR_PWREN_CYCLES);
  DL_WWDT_initWatchdogMode(WWDT0, DL_WWDT_CLOCK_DIVIDE_1, p, DL_WWDT_STOP_IN_SLEEP, DL_WWDT_WINDOW_PERIOD_0, DL_WWDT_WINDOW_PERIOD_0);
  fr_iwdg_on = 1;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_IWDG_Refresh(IWDG_HandleTypeDef *h) { (void)h; DL_WWDT_restart(WWDT0); return HAL_OK; }

/* ================= shared GPIO vector ================= */
#if !defined(FR_SMALL) || defined(FR_WANT_GPIO_IRQ)
#ifdef FR_BOARD_C1104
void GPIOA_IRQHandler(void) { gpio_irq(GPIOA); }      /* the C1104 has no interrupt groups: GPIOA has its own vector */
#else
void GROUP1_IRQHandler(void) {
  switch (DL_Interrupt_getPendingGroup(DL_INTERRUPT_GROUP_1)) {
    case DL_INTERRUPT_GROUP1_IIDX_GPIOA: gpio_irq(GPIOA); break;
#ifndef FR_SMALL
    case DL_INTERRUPT_GROUP1_IIDX_GPIOB: gpio_irq(GPIOB); break;
#endif
#ifdef FR_PORT_C
    case DL_INTERRUPT_GROUP1_IIDX_GPIOC: gpio_irq((GPIO_Regs *)GPIOC_BASE); break;
#endif
    default: break;
  }
}
#endif
#endif

#include "stm32_hal_rcc_notify.inc"   /* re-derive baud, I2C, SPI and timer clocks after a clock switch (needs this file's statics) */
#endif /* __MSPM33C321A__ */

/* STM32 HAL on MSPM0: LPTIM on a low-power timer, DMA callback registration. Declarations: stm32_hal_more.h.
   Nothing here has run on a board yet: it builds, and the file counts in coverage/ say so ("builds only"). */
#include "stm32_hal_mspm0.h"

/* ---- DMA callbacks: the DMA interrupt already calls these handle members ---- */
#ifndef __MSPM33C321A__   /* the MSPM33C321A has these in stm32_hal_mpu_mspm33.inc */
HAL_StatusTypeDef HAL_DMA_RegisterCallback(DMA_HandleTypeDef *h, HAL_DMA_CallbackIDTypeDef id, void (*cb)(DMA_HandleTypeDef *)) {
  if (!h) return HAL_ERROR;
  switch (id) {
    case HAL_DMA_XFER_CPLT_CB_ID: h->XferCpltCallback = cb; return HAL_OK;
    case HAL_DMA_XFER_HALFCPLT_CB_ID: h->XferHalfCpltCallback = cb; return HAL_OK;
    case HAL_DMA_XFER_ERROR_CB_ID: h->XferErrorCallback = cb; return HAL_OK;
    case HAL_DMA_XFER_ABORT_CB_ID: h->XferAbortCallback = cb; return HAL_OK;
    default: return HAL_ERROR;
  }
}
HAL_StatusTypeDef HAL_DMA_UnRegisterCallback(DMA_HandleTypeDef *h, HAL_DMA_CallbackIDTypeDef id) {
  if (!h) return HAL_ERROR;
  if (id == HAL_DMA_XFER_ALL_CB_ID) { h->XferCpltCallback = h->XferHalfCpltCallback = h->XferErrorCallback = h->XferAbortCallback = 0; return HAL_OK; }
  return HAL_DMA_RegisterCallback(h, id, 0);
}

#endif

/* The Cortex MPU calls are in stm32_hal_cortex.c. */

/* ---- LPTIM ----
   ST's LPTIM1 counts up from 0 to ARR on a 32.768 kHz clock (LSE or LSI) through a 1 to 128 prescaler. Here LPTIM1 is the chip's TIMG8 on LFCLK
   (also 32.768 kHz) through a prescaler of 1 to 128. TI's timers count down from the load value, so the up-counter ST's code reads is period minus the
   count, as in the layer's TIM code. What is real: counter mode, timeout mode and one-pulse mode with a software trigger, the compare-match and
   auto-reload-match callbacks, ReadCounter, ReadAutoReload, ReadCompare. What returns HAL_ERROR: an external clock (ULPTIM), an external counter
   source, a hardware trigger, the encoder and capture modes. The PWM and the compare run inside the timer; the layer does not route the waveform to a pin. */
#if defined(TIMG8_BASE) && !defined(__MSPM0L2228__)   /* on the LP-MSPM0L2228 TIMG8 is ST's TIM2 and TIM5 (hardware-proven): LPTIM there returns HAL_ERROR */
#define LP_TIM TIMG8
#define LP_IRQ TIMG8_INT_IRQn
static LPTIM_HandleTypeDef *g_lp;
static int lp_ok(LPTIM_HandleTypeDef *h) { return h && h->Instance == LPTIM1; }
static uint32_t lp_div(uint32_t p) {
  if (p == LPTIM_PRESCALER_DIV2) return 2u; if (p == LPTIM_PRESCALER_DIV4) return 4u; if (p == LPTIM_PRESCALER_DIV8) return 8u; if (p == LPTIM_PRESCALER_DIV16) return 16u;
  if (p == LPTIM_PRESCALER_DIV32) return 32u; if (p == LPTIM_PRESCALER_DIV64) return 64u; if (p == LPTIM_PRESCALER_DIV128) return 128u; return 1u;
}
__weak void HAL_LPTIM_MspInit(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_MspDeInit(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_CompareMatchCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_AutoReloadMatchCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_TriggerCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_CompareWriteCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_AutoReloadWriteCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_DirectionUpCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_DirectionDownCallback(LPTIM_HandleTypeDef *h) { (void)h; }
void HAL_LPTIM_IRQHandler(LPTIM_HandleTypeDef *h) { (void)h; }       /* ST's _it.c calls this; the layer's own vector does the work, as for the TIM calls */
HAL_StatusTypeDef HAL_LPTIM_Init(LPTIM_HandleTypeDef *h) {
  if (!lp_ok(h)) return HAL_ERROR;
  if (h->Init.Clock.Source != LPTIM_CLOCKSOURCE_APBCLOCK_LPOSC) { h->State = HAL_LPTIM_STATE_ERROR; return HAL_ERROR; }    /* ULPTIM: a pin as the clock */
  if (h->Init.CounterSource != LPTIM_COUNTERSOURCE_INTERNAL) { h->State = HAL_LPTIM_STATE_ERROR; return HAL_ERROR; }       /* pulse counting on a pin */
  if (h->State == HAL_LPTIM_STATE_RESET) { h->Lock = HAL_UNLOCKED; HAL_LPTIM_MspInit(h); }
  h->State = HAL_LPTIM_STATE_BUSY;
  DL_Timer_reset(LP_TIM); DL_Timer_enablePower(LP_TIM); delay_cycles(FR_PWREN_CYCLES);
  uint32_t d = lp_div(h->Init.Clock.Prescaler);
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_LFCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = (uint8_t)(d - 1u) };
  DL_Timer_setClockConfig(LP_TIM, &cc);
  h->State = HAL_LPTIM_STATE_READY;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_LPTIM_DeInit(LPTIM_HandleTypeDef *h) {
  if (!lp_ok(h)) return HAL_ERROR;
  DL_Timer_stopCounter(LP_TIM); DL_Timer_disableClock(LP_TIM); DL_Timer_disablePower(LP_TIM);
  HAL_LPTIM_MspDeInit(h); h->State = HAL_LPTIM_STATE_RESET; g_lp = 0;
  return HAL_OK;
}
/* period = ARR (ST counts 0..ARR); cmp = compare value in the same up-counting sense (use_cmp 2: timeout mode, which ST starts from a trigger); one_shot stops after one period */
static HAL_StatusTypeDef lp_start(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t cmp, int use_cmp, int one_shot, int it) {
  if (!lp_ok(h) || h->State != HAL_LPTIM_STATE_READY) return HAL_ERROR;
  if (h->Init.Trigger.Source != LPTIM_TRIGSOURCE_SOFTWARE && (use_cmp == 2 || one_shot)) return HAL_ERROR;   /* a hardware trigger starts these modes in ST: no pin here */
  if (period == 0u || period > 0xFFFFu) return HAL_ERROR;                                                  /* TIMG8 is 16 bits wide, as LPTIM1 */
  h->State = HAL_LPTIM_STATE_BUSY; h->fr_period = period; h->fr_cmp = cmp; g_lp = h;
  DL_Timer_stopCounter(LP_TIM);
  DL_Timer_TimerConfig tc = { .timerMode = one_shot ? DL_TIMER_TIMER_MODE_ONE_SHOT : DL_TIMER_TIMER_MODE_PERIODIC, .period = period, .startTimer = DL_TIMER_STOP };
  DL_Timer_initTimerMode(LP_TIM, &tc);
  uint32_t m = DL_TIMER_INTERRUPT_ZERO_EVENT;
  if (use_cmp) {
    DL_Timer_setCaptureCompareValue(LP_TIM, cmp >= period ? 0u : period - cmp, DL_TIMER_CC_0_INDEX);
    m |= DL_TIMER_INTERRUPT_CC0_DN_EVENT;
  }
  DL_Timer_clearInterruptStatus(LP_TIM, 0xFFFFFFFFu);
  if (it) { DL_Timer_enableInterrupt(LP_TIM, m); NVIC_EnableIRQ(LP_IRQ); } else DL_Timer_disableInterrupt(LP_TIM, 0xFFFFFFFFu);
  DL_Timer_enableClock(LP_TIM);
  DL_Timer_startCounter(LP_TIM);
  return HAL_OK;
}
static HAL_StatusTypeDef lp_stop(LPTIM_HandleTypeDef *h) {
  if (!lp_ok(h)) return HAL_ERROR;
  DL_Timer_stopCounter(LP_TIM); DL_Timer_disableInterrupt(LP_TIM, 0xFFFFFFFFu); h->State = HAL_LPTIM_STATE_READY;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_LPTIM_Counter_Start(LPTIM_HandleTypeDef *h, uint32_t period) { return lp_start(h, period, 0u, 0, 0, 0); }
HAL_StatusTypeDef HAL_LPTIM_Counter_Start_IT(LPTIM_HandleTypeDef *h, uint32_t period) { return lp_start(h, period, 0u, 0, 0, 1); }
HAL_StatusTypeDef HAL_LPTIM_Counter_Stop(LPTIM_HandleTypeDef *h) { return lp_stop(h); }
HAL_StatusTypeDef HAL_LPTIM_Counter_Stop_IT(LPTIM_HandleTypeDef *h) { return lp_stop(h); }
HAL_StatusTypeDef HAL_LPTIM_PWM_Start(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse) { return lp_start(h, period, pulse, 1, 0, 0); }
HAL_StatusTypeDef HAL_LPTIM_PWM_Start_IT(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse) { return lp_start(h, period, pulse, 1, 0, 1); }
HAL_StatusTypeDef HAL_LPTIM_PWM_Stop(LPTIM_HandleTypeDef *h) { return lp_stop(h); }
HAL_StatusTypeDef HAL_LPTIM_PWM_Stop_IT(LPTIM_HandleTypeDef *h) { return lp_stop(h); }
HAL_StatusTypeDef HAL_LPTIM_OnePulse_Start(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse) { return lp_start(h, period, pulse, 1, 1, 0); }
HAL_StatusTypeDef HAL_LPTIM_OnePulse_Start_IT(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse) { return lp_start(h, period, pulse, 1, 1, 1); }
HAL_StatusTypeDef HAL_LPTIM_OnePulse_Stop(LPTIM_HandleTypeDef *h) { return lp_stop(h); }
HAL_StatusTypeDef HAL_LPTIM_OnePulse_Stop_IT(LPTIM_HandleTypeDef *h) { return lp_stop(h); }
HAL_StatusTypeDef HAL_LPTIM_SetOnce_Start(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse) { return lp_start(h, period, pulse, 1, 1, 0); }
HAL_StatusTypeDef HAL_LPTIM_SetOnce_Start_IT(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t pulse) { return lp_start(h, period, pulse, 1, 1, 1); }
HAL_StatusTypeDef HAL_LPTIM_SetOnce_Stop(LPTIM_HandleTypeDef *h) { return lp_stop(h); }
HAL_StatusTypeDef HAL_LPTIM_SetOnce_Stop_IT(LPTIM_HandleTypeDef *h) { return lp_stop(h); }
/* timeout mode: ST restarts the count on a trigger edge and raises compare-match if no trigger comes within `timeout` counts. Only the software trigger
   exists here, so the trigger is the start and the compare-match comes `timeout` counts later. */
HAL_StatusTypeDef HAL_LPTIM_TimeOut_Start(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t timeout) { return lp_start(h, period, timeout, 2, 0, 0); }
HAL_StatusTypeDef HAL_LPTIM_TimeOut_Start_IT(LPTIM_HandleTypeDef *h, uint32_t period, uint32_t timeout) { return lp_start(h, period, timeout, 2, 0, 1); }
HAL_StatusTypeDef HAL_LPTIM_TimeOut_Stop(LPTIM_HandleTypeDef *h) { return lp_stop(h); }
HAL_StatusTypeDef HAL_LPTIM_TimeOut_Stop_IT(LPTIM_HandleTypeDef *h) { return lp_stop(h); }
uint32_t HAL_LPTIM_ReadCounter(LPTIM_HandleTypeDef *h) { return h->fr_period - DL_Timer_getTimerCount(LP_TIM); }
uint32_t HAL_LPTIM_ReadAutoReload(LPTIM_HandleTypeDef *h) { return h->fr_period; }
uint32_t HAL_LPTIM_ReadCompare(LPTIM_HandleTypeDef *h) { return h->fr_cmp; }
void TIMG8_IRQHandler(void) {
  LPTIM_HandleTypeDef *h = g_lp;
  switch (DL_Timer_getPendingInterrupt(LP_TIM)) {
    case DL_TIMER_IIDX_ZERO: if (h) HAL_LPTIM_AutoReloadMatchCallback(h); break;
    case DL_TIMER_IIDX_CC0_DN: if (h) HAL_LPTIM_CompareMatchCallback(h); break;
    default: break;
  }
}
#else
/* a chip without TIMG8: the generated calls (stm32_hal_absent.c) are not built for these names, so give the same failing forms here */
#define LP_FAIL(sig) sig { (void)h; return HAL_ERROR; }
__weak void HAL_LPTIM_MspInit(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_MspDeInit(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_CompareMatchCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_AutoReloadMatchCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_TriggerCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_CompareWriteCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_AutoReloadWriteCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_DirectionUpCallback(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_DirectionDownCallback(LPTIM_HandleTypeDef *h) { (void)h; }
void HAL_LPTIM_IRQHandler(LPTIM_HandleTypeDef *h) { (void)h; }
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_Init(LPTIM_HandleTypeDef *h))
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_DeInit(LPTIM_HandleTypeDef *h))
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_PWM_Stop(LPTIM_HandleTypeDef *h))
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_PWM_Stop_IT(LPTIM_HandleTypeDef *h))
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_OnePulse_Stop(LPTIM_HandleTypeDef *h))
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_OnePulse_Stop_IT(LPTIM_HandleTypeDef *h))
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_SetOnce_Stop(LPTIM_HandleTypeDef *h))
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_SetOnce_Stop_IT(LPTIM_HandleTypeDef *h))
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_TimeOut_Stop(LPTIM_HandleTypeDef *h))
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_TimeOut_Stop_IT(LPTIM_HandleTypeDef *h))
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_Counter_Stop(LPTIM_HandleTypeDef *h))
LP_FAIL(HAL_StatusTypeDef HAL_LPTIM_Counter_Stop_IT(LPTIM_HandleTypeDef *h))
#define LP_FAIL3(name) HAL_StatusTypeDef name(LPTIM_HandleTypeDef *h, uint32_t a, uint32_t b) { (void)h; (void)a; (void)b; return HAL_ERROR; }
LP_FAIL3(HAL_LPTIM_PWM_Start) LP_FAIL3(HAL_LPTIM_PWM_Start_IT) LP_FAIL3(HAL_LPTIM_OnePulse_Start) LP_FAIL3(HAL_LPTIM_OnePulse_Start_IT)
LP_FAIL3(HAL_LPTIM_SetOnce_Start) LP_FAIL3(HAL_LPTIM_SetOnce_Start_IT) LP_FAIL3(HAL_LPTIM_TimeOut_Start) LP_FAIL3(HAL_LPTIM_TimeOut_Start_IT)
HAL_StatusTypeDef HAL_LPTIM_Counter_Start(LPTIM_HandleTypeDef *h, uint32_t a) { (void)h; (void)a; return HAL_ERROR; }
HAL_StatusTypeDef HAL_LPTIM_Counter_Start_IT(LPTIM_HandleTypeDef *h, uint32_t a) { (void)h; (void)a; return HAL_ERROR; }
uint32_t HAL_LPTIM_ReadCounter(LPTIM_HandleTypeDef *h) { (void)h; return 0u; }
uint32_t HAL_LPTIM_ReadAutoReload(LPTIM_HandleTypeDef *h) { (void)h; return 0u; }
uint32_t HAL_LPTIM_ReadCompare(LPTIM_HandleTypeDef *h) { (void)h; return 0u; }
#endif

/* ---- UART ---- */
HAL_StatusTypeDef HAL_UART_AbortReceive_IT(UART_HandleTypeDef *h) { HAL_UART_AbortReceive(h); HAL_UART_AbortReceiveCpltCallback(h); return HAL_OK; }
HAL_StatusTypeDef HAL_UART_AbortTransmit_IT(UART_HandleTypeDef *h) { HAL_UART_AbortTransmit(h); HAL_UART_AbortTransmitCpltCallback(h); return HAL_OK; }
__weak void HAL_UART_AbortTransmitCpltCallback(UART_HandleTypeDef *h) { (void)h; }
/* HAL_HalfDuplex_Init runs as full duplex on the two pins (stm32_hal_extra.c), so both directions are on already: nothing to switch */
HAL_StatusTypeDef HAL_HalfDuplex_EnableReceiver(UART_HandleTypeDef *h) { (void)h; return HAL_OK; }
HAL_StatusTypeDef HAL_HalfDuplex_EnableTransmitter(UART_HandleTypeDef *h) { (void)h; return HAL_OK; }

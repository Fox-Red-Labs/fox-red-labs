/* ST's LPTIM pulse counter on a general-purpose timer in edge-count mode (LP-MSPM0L1306: TIMG1, LP-MSPM0C1104: TIMG8). Included by stm32_hal_small.c.
   Input: with LPTIM_COUNTERSOURCE_EXTERNAL the timer counts rising edges of its capture input 0. By default that is a pad (L1306: PA14, the S2 button, TIMG1_CCP0 with a
   pull-up; C1104: PA0, TIMG8_CCP0); a build with -DFR_LPTIM_FABRIC feeds it from the event fabric instead: capture input 0 takes subscriber 0, which listens
   to channel FR_LPTIM_CHAN (default 1), so a timer that publishes its period event on that channel is counted with no wire (the meter proof, test/small/meter_proof.c).
   The counter counts up from 0 to Period; the match calls HAL_LPTIM_AutoReloadMatchCallback and the count wraps to 0, as ST's. */
#ifndef FR_LPTIM_CHAN
#define FR_LPTIM_CHAN 1
#endif
static LPTIM_HandleTypeDef *g_lptim;
#ifdef FR_LPTIM_FABRIC
/* No wire: a second timer makes the pulses. Its period event goes out on the event fabric channel and the counting timer takes it as its input. FR_LPTIM_GEN_HZ is the
   pulse rate (default 100 per second). -DFR_LPTIM_GEN_COUNT also counts the pulses in the generator's own interrupt, in fr_lptim_gen_n, for a check against the hardware count
   (that interrupt wakes the CPU at the pulse rate: leave it off for the sleeping run). */
#ifndef FR_LPTIM_GEN_HZ
#define FR_LPTIM_GEN_HZ 100u
#endif
#ifdef FR_BOARD_L1306
#define FR_GEN_TIMER TIMG0
#define FR_GEN_IRQn TIMG0_INT_IRQn
#else
#define FR_GEN_TIMER TIMA0
#define FR_GEN_IRQn TIMA0_INT_IRQn
#endif
volatile uint32_t fr_lptim_gen_n;
static void lptim_gen_start(void) {
  GPTIMER_Regs *g = (GPTIMER_Regs *)FR_GEN_TIMER;
  DL_Timer_reset(g); DL_Timer_enablePower(g); delay_cycles(64);
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 99 };
  DL_Timer_setClockConfig(g, &cc);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = FR_BUSCLK_HZ / 100u / FR_LPTIM_GEN_HZ - 1u, .startTimer = DL_TIMER_STOP };
  DL_Timer_initTimerMode(g, &tc);
  DL_Timer_setPublisherChanID(g, DL_TIMER_PUBLISHER_INDEX_0, FR_LPTIM_CHAN);
  DL_Timer_enableEvent(g, DL_TIMER_EVENT_ROUTE_1, DL_TIMER_EVENT_ZERO_EVENT);
#ifdef FR_LPTIM_GEN_COUNT
  DL_Timer_clearInterruptStatus(g, DL_TIMER_INTERRUPT_ZERO_EVENT); DL_Timer_enableInterrupt(g, DL_TIMER_INTERRUPT_ZERO_EVENT); NVIC_EnableIRQ(FR_GEN_IRQn);
#endif
  DL_Timer_enableClock(g); DL_Timer_startCounter(g);
}
#endif
__weak void HAL_LPTIM_MspInit(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_MspDeInit(LPTIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_LPTIM_AutoReloadMatchCallback(LPTIM_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_LPTIM_Init(LPTIM_HandleTypeDef *h) {
  if (h->Init.CounterSource != LPTIM_COUNTERSOURCE_EXTERNAL) return HAL_ERROR;   /* internal-clock LPTIM (timeout, PWM) is not mapped */
  GPTIMER_Regs *t = h->Instance;
  DL_Timer_reset(t); DL_Timer_enablePower(t); delay_cycles(64);
  HAL_LPTIM_MspInit(h);
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0 };
  DL_Timer_setClockConfig(t, &cc);
  h->State = 1; h->fr_wraps = 0; g_lptim = h;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_LPTIM_DeInit(LPTIM_HandleTypeDef *h) { DL_Timer_stopCounter(h->Instance); DL_Timer_disableClock(h->Instance); h->State = 0; HAL_LPTIM_MspDeInit(h); return HAL_OK; }
static HAL_StatusTypeDef lptim_start(LPTIM_HandleTypeDef *h, uint32_t period, int it) {
  GPTIMER_Regs *t = h->Instance;
  if (period == 0 || period > 0xFFFFu) return HAL_ERROR;
  h->fr_period = period; h->fr_wraps = 0;
  DL_Timer_CompareConfig cmp = { .compareMode = DL_TIMER_COMPARE_MODE_EDGE_COUNT_UP, .count = period, .startTimer = DL_TIMER_STOP,
    .edgeDetectMode = h->Init.UltraLowPowerClock.Polarity == LPTIM_CLOCKPOLARITY_FALLING ? DL_TIMER_COMPARE_EDGE_DETECTION_MODE_FALLING : DL_TIMER_COMPARE_EDGE_DETECTION_MODE_RISING,
    .inputChan = DL_TIMER_INPUT_CHAN_0, .inputInvMode = DL_TIMER_CC_INPUT_INV_NOINVERT };
  DL_Timer_initCompareMode(t, &cmp);
#ifndef FR_LPTIM_FABRIC
  DL_GPIO_initPeripheralInputFunctionFeatures(FR_LPTIM_PINCM, FR_LPTIM_PF, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  DL_Timer_setCaptureCompareInput(t, DL_TIMER_CC_INPUT_INV_NOINVERT, DL_TIMER_CC_IN_SEL_CCPX, DL_TIMER_CC_0_INDEX);
#else
  DL_Timer_setCaptureCompareInput(t, DL_TIMER_CC_INPUT_INV_NOINVERT, DL_TIMER_CC_IN_SEL_FSUB0, DL_TIMER_CC_0_INDEX);
  DL_Timer_setSubscriberChanID(t, DL_TIMER_SUBSCRIBER_INDEX_0, FR_LPTIM_CHAN);
#endif
  DL_Timer_clearInterruptStatus(t, DL_TIMER_INTERRUPT_LOAD_EVENT | DL_TIMER_INTERRUPT_ZERO_EVENT);
  if (it) { DL_Timer_enableInterrupt(t, DL_TIMER_INTERRUPT_LOAD_EVENT); NVIC_EnableIRQ(FR_LPTIM_IRQn); }
  DL_Timer_enableClock(t);
  DL_Timer_startCounter(t);
#ifdef FR_LPTIM_FABRIC
  lptim_gen_start();
#endif
  h->State = 2;
  return HAL_OK;
}
HAL_StatusTypeDef HAL_LPTIM_Counter_Start(LPTIM_HandleTypeDef *h, uint32_t p) { return lptim_start(h, p, 0); }
HAL_StatusTypeDef HAL_LPTIM_Counter_Start_IT(LPTIM_HandleTypeDef *h, uint32_t p) { return lptim_start(h, p, 1); }
HAL_StatusTypeDef HAL_LPTIM_Counter_Stop(LPTIM_HandleTypeDef *h) { DL_Timer_stopCounter(h->Instance); h->State = 1; return HAL_OK; }
HAL_StatusTypeDef HAL_LPTIM_Counter_Stop_IT(LPTIM_HandleTypeDef *h) { DL_Timer_disableInterrupt(h->Instance, DL_TIMER_INTERRUPT_LOAD_EVENT); return HAL_LPTIM_Counter_Stop(h); }
uint32_t HAL_LPTIM_ReadCounter(LPTIM_HandleTypeDef *h) { return DL_Timer_getTimerCount(h->Instance); }
uint32_t HAL_LPTIM_ReadAutoReload(LPTIM_HandleTypeDef *h) { return h->fr_period; }
void fr_lptim_it(LPTIM_HandleTypeDef *h, uint32_t it, int on) {
  if (!(it & LPTIM_IT_ARRM)) return;                                  /* ARROK (a register write completed) has no equivalent: accepted */
  if (on) { DL_Timer_enableInterrupt(h->Instance, DL_TIMER_INTERRUPT_LOAD_EVENT); NVIC_EnableIRQ(FR_LPTIM_IRQn); } else DL_Timer_disableInterrupt(h->Instance, DL_TIMER_INTERRUPT_LOAD_EVENT);
}
void HAL_LPTIM_IRQHandler(LPTIM_HandleTypeDef *h) { (void)h; }       /* ST's _it.c calls this; the shim's own vector does the work */
/* called from the chip timer's vector (stm32_hal_mspm0.c tim_vector) for events of the LPTIM1 timer */
int fr_lptim_vector(GPTIMER_Regs *t) {
#if defined(FR_LPTIM_FABRIC) && defined(FR_LPTIM_GEN_COUNT)
  if (t == (GPTIMER_Regs *)FR_GEN_TIMER) { if (DL_Timer_getPendingInterrupt(t) == DL_TIMER_IIDX_ZERO) fr_lptim_gen_n++; return 1; }
#endif
  LPTIM_HandleTypeDef *h = g_lptim;
  if (!h || h->Instance != t) return 0;
  uint32_t ev = DL_Timer_getPendingInterrupt(t);
  if (ev == DL_TIMER_IIDX_LOAD || ev == DL_TIMER_IIDX_ZERO) { h->fr_wraps++; HAL_LPTIM_AutoReloadMatchCallback(h); }
  return 1;
}

/* STM32 HAL encoder mode on a timer: HAL_TIM_Encoder_Init, _Start, _Stop, _Start_IT, _Stop_IT, HAL_TIM_Encoder_MspInit, __HAL_TIM_IS_TIM_COUNTING_DOWN.
   Included by stm32_hal_mspm0.c after the timer code, only when the program calls one of these names (build.sh scans the program's objects and passes -DFR_WANT_ENC=1),
   so a program that does not use them compiles the same file as before. Expectation: port/EXPECTATION-encoder-injected-2026-12-11.txt. Builds only until three board runs pass.

   ST: a general timer counts the edges of TI1 and TI2 as a quadrature decoder: up when TI1 leads TI2, wrap at ARR, update event at each wrap, 4 counts per cycle in TI12.
   Here: the chip's quadrature interface (QEI) of TIMG8 to TIMG11 (SysConfig device data: QEI module on TIMG8-11, ti/driverlib/.meta/Common.js getTimerInstances("QEI")).
     PHA is capture channel 0 (CCP0), PHB capture channel 1 (CCP1): ST channel 1 and 2 must sit on these two chip channels (a route that swaps them is handled).
     DL_Timer_configQEI (dl_timer.h) sets the counter to up/down under the QEI inputs, DL_Timer_setLoadValue the wrap value.
   The read-out is the layer's own (fr_tim_get_counter: period minus the chip counter), so the chip must count DOWN where ST counts up: phase A is inverted in the QEI input.
   Only a QEI timer works: any other timer (every ST timer on the LP-MSPM0G3507 and LP-MSPM0G5187, the ones that map to TIMG0, TIMG6, TIMG7, TIMA0) returns HAL_ERROR from Init.
   There is no software decoder: it would need the two pads (known only in a pin-map build), a hook in the shared GPIO vector and a RAM counter behind __HAL_TIM_GET_COUNTER.
   What is not carried: the capture filter (IC1Filter, IC2Filter are read and ignored), an input prescaler other than DIV1, INDIRECTTI and TRC selection and BOTHEDGE polarity (HAL_ERROR),
   a period above 65535 (the QEI timers are 16 bit: HAL_ERROR), and the count per cycle in TI1 or TI2 mode (the chip counts every decoded edge, so TI1 and TI2 count as TI12 does). */
#ifndef FR_ENC_FLIP
#define FR_ENC_FLIP 0u      /* 1 reverses the count direction in one place, if the board test finds the chip's "up" is B leading A */
#endif
static uint8_t g_enc_on[FR_TRGO_N];            /* per chip timer slot: 1 once HAL_TIM_Encoder_Init succeeded */

static int fr_enc_qei(TIM_TypeDef *t) {
  uintptr_t b = (uintptr_t)t;
#ifdef TIMG8_BASE
  if (b == (uintptr_t)TIMG8_BASE) return 1;
#endif
#ifdef TIMG9_BASE
  if (b == (uintptr_t)TIMG9_BASE) return 1;
#endif
#ifdef TIMG10_BASE
  if (b == (uintptr_t)TIMG10_BASE) return 1;
#endif
#ifdef TIMG11_BASE
  if (b == (uintptr_t)TIMG11_BASE) return 1;
#endif
  return 0;
}
static int fr_enc_is(TIM_TypeDef *t) { int i = tim_idx(t); return i >= 0 && g_enc_on[i]; }
static void fr_enc_set(TIM_HandleTypeDef *h, uint32_t v) {     /* DriverLib: a write to the counter while it counts is unpredictable, so stop, write, start */
  GPTIMER_Regs *t = h->Instance; int run = DL_Timer_isRunning(t);
  if (v > h->fr_period) v = h->fr_period;
  DL_Timer_stopCounter(t); DL_Timer_setTimerCount(t, h->fr_period - v); if (run) DL_Timer_startCounter(t);
}
uint32_t fr_tim_counting_down(TIM_HandleTypeDef *h) {          /* ST's DIR bit: 1 while the ST counter decreases = the chip's counter increases */
  return fr_enc_is(h->Instance) && DL_Timer_getQEIDirection(h->Instance) == DL_TIMER_QEI_DIR_UP;
}
__weak void HAL_TIM_Encoder_MspInit(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_Encoder_MspDeInit(TIM_HandleTypeDef *h) { (void)h; }
HAL_StatusTypeDef HAL_TIM_Encoder_Init(TIM_HandleTypeDef *h, TIM_Encoder_InitTypeDef *c) {
  if (!h || !c) return HAL_ERROR;
  TIM_TypeDef *t = h->Instance; int i = tim_idx(t);
  if (i < 0 || !fr_enc_qei(t)) return HAL_ERROR;                                       /* no quadrature interface on this chip timer */
  if (c->EncoderMode != TIM_ENCODERMODE_TI1 && c->EncoderMode != TIM_ENCODERMODE_TI2 && c->EncoderMode != TIM_ENCODERMODE_TI12) return HAL_ERROR;
  if (c->IC1Selection != TIM_ICSELECTION_DIRECTTI || c->IC2Selection != TIM_ICSELECTION_DIRECTTI) return HAL_ERROR;
  if (c->IC1Prescaler != TIM_ICPSC_DIV1 || c->IC2Prescaler != TIM_ICPSC_DIV1) return HAL_ERROR;
  if ((c->IC1Polarity != TIM_ICPOLARITY_RISING && c->IC1Polarity != TIM_ICPOLARITY_FALLING) || (c->IC2Polarity != TIM_ICPOLARITY_RISING && c->IC2Polarity != TIM_ICPOLARITY_FALLING)) return HAL_ERROR;
  if (h->Init.Period > 0xFFFFu) return HAL_ERROR;
  uint32_t c1 = tim_cc(h, TIM_CHANNEL_1), c2 = tim_cc(h, TIM_CHANNEL_2);
  if (!((c1 == 0u && c2 == 1u) || (c1 == 1u && c2 == 0u))) return HAL_ERROR;           /* ST channel 1 and 2 must be the chip's channel 0 and 1 */
  uint32_t swap = c1 == 1u, f1 = c->IC1Polarity == TIM_ICPOLARITY_FALLING, f2 = c->IC2Polarity == TIM_ICPOLARITY_FALLING;
  /* chip channel 0 carries ST channel 1 (unswapped) or 2. The base inversion of phase A makes the chip count down where ST counts up (see the top of the file). */
  uint32_t inv0 = (1u ^ swap ^ FR_ENC_FLIP ^ (swap ? f2 : f1)) & 1u, inv1 = (swap ? f1 : f2) & 1u;
  tim_power(h);
  h->fr_period = h->Init.Period;                                                       /* the wrap value is ST's ARR: no time scaling for a counter of edges */
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_BUSCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0u };
  DL_Timer_setClockConfig(t, &cc);
  DL_Timer_configQEI(t, DL_TIMER_QEI_MODE_2_INPUT, inv0 ? DL_TIMER_CC_INPUT_INV_INVERT : DL_TIMER_CC_INPUT_INV_NOINVERT, DL_TIMER_CC_0_INDEX);
  DL_Timer_configQEI(t, DL_TIMER_QEI_MODE_2_INPUT, inv1 ? DL_TIMER_CC_INPUT_INV_INVERT : DL_TIMER_CC_INPUT_INV_NOINVERT, DL_TIMER_CC_1_INDEX);
  DL_Timer_setLoadValue(t, h->fr_period);
  g_tim[i] = h; g_enc_on[i] = 1u;
#ifdef FR_ST_TIM_ROUTES
  { const fr_st_tim_route_t *r = tim_rt(t);                                            /* the route names the pads: mux them as the capture channels */
    for (uint32_t n = 0; r && n < 2u; n++) if (r->cm[n] != 0xFFu) DL_GPIO_initPeripheralInputFunction(r->cm[n], r->pf[n]); }
#endif
  HAL_TIM_Encoder_MspInit(h);
  DL_Timer_enableClock(t);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Encoder_DeInit(TIM_HandleTypeDef *h) {
  int i = tim_idx(h->Instance); if (i >= 0) g_enc_on[i] = 0u;
  DL_Timer_stopCounter(h->Instance); DL_Timer_disableClock(h->Instance); HAL_TIM_Encoder_MspDeInit(h); return HAL_OK;
}
static int fr_enc_chan_ok(uint32_t ch) { return ch == TIM_CHANNEL_1 || ch == TIM_CHANNEL_2 || ch == TIM_CHANNEL_ALL; }
HAL_StatusTypeDef HAL_TIM_Encoder_Start(TIM_HandleTypeDef *h, uint32_t ch) {
  if (!fr_enc_is(h->Instance) || !fr_enc_chan_ok(ch)) return HAL_ERROR;
  DL_Timer_startCounter(h->Instance); return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Encoder_Stop(TIM_HandleTypeDef *h, uint32_t ch) {
  if (!fr_enc_is(h->Instance) || !fr_enc_chan_ok(ch)) return HAL_ERROR;
  DL_Timer_stopCounter(h->Instance); return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Encoder_Start_IT(TIM_HandleTypeDef *h, uint32_t ch) {
  if (!fr_enc_is(h->Instance) || !fr_enc_chan_ok(ch)) return HAL_ERROR;
  uint32_t m = DL_TIMER_INTERRUPT_ZERO_EVENT | DL_TIMER_INTERRUPT_LOAD_EVENT;          /* a wrap in either direction: the zero event and the load event */
  DL_Timer_clearInterruptStatus(h->Instance, m); DL_Timer_enableInterrupt(h->Instance, m);
  NVIC_EnableIRQ(tim_irq(h->Instance));
  DL_Timer_startCounter(h->Instance); return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Encoder_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch) {
  if (!fr_enc_is(h->Instance) || !fr_enc_chan_ok(ch)) return HAL_ERROR;
  DL_Timer_disableInterrupt(h->Instance, DL_TIMER_INTERRUPT_ZERO_EVENT | DL_TIMER_INTERRUPT_LOAD_EVENT);
  DL_Timer_stopCounter(h->Instance); return HAL_OK;
}

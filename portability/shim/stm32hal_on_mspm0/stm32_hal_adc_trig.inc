/* STM32 HAL ADC started by a timer (included by stm32_hal_mspm0.c ahead of the ADC code, for every chip but the MSPM33).
   ST: ExternalTrigConv names a timer output (TIMx_TRGO, TIMx_TRGO2 or an OCxREF as TIMx_CCn) and ExternalTrigConvEdge is not NONE, so the timer starts each conversion.
   Here: the timer publishes the matching event on event channel FR_ADC_EVT_CH and the ADC subscribes to that channel with its trigger source set to EVENT.
   Which event follows from the timer's own TRGO selection (HAL_TIMEx_MasterConfigSynchronization, stm32_hal_timex.inc):
     UPDATE                 the zero event, once per timer period (not with a repetition counter)
     OC1 (compare pulse)    the compare-match event of ST channel 1 (the layer's timers count down, so the DN event)
     OCxREF and Tx_CCn      ADC edge RISING: zero for PWM mode 1, compare match for PWM mode 2; FALLING the other; RISINGFALLING both
     anything else          HAL_ERROR when the ADC is started (RESET, ENABLE, ENCODER_CLK, TRGO2 OC5REF and OC6REF and their combinations)
   A trigger the chip cannot route (an EXTI line, LPTIM, HRTIM, a timer the layer has no chip timer for) returns HAL_ERROR from HAL_ADC_Init.
   A handle whose edge is NONE, or whose trigger is ADC_SOFTWARE_START, is a software start and none of this runs.
   On the small boards the timer forms are built only when the program calls HAL_TIMEx_MasterConfigSynchronization (build.sh sets FR_WANT_ADC_TRIG); otherwise an
   edge other than NONE returns HAL_ERROR from HAL_ADC_Init there. Expectation: port/EXPECTATION-trgo-deadtime-2026-12-11.txt. */
#ifndef FR_ADC_EVT_CH
#define FR_ADC_EVT_CH 1u          /* event fabric channel from the trigger timer to the ADC (also the channel the LPTIM meter listens on, stm32_hal_lptim.inc) */
#endif

typedef struct { TIM_TypeDef *t; uint8_t which, n, ed; } fr_adct_t;   /* which: 0 TRGO, 1 TRGO2, 2 OCxREF named by the ADC (n = ST channel 0..3); ed: 1 rising, 2 falling, 3 both */

/* the timer side (stm32_hal_timex.inc) */
static int fr_trgo_known(TIM_TypeDef *t);                      /* the layer has a slot for this chip timer */
static uint8_t fr_trgo_get(TIM_TypeDef *t, int second);        /* stored selection: kind << 2 | channel; 0 for none or one the chip cannot route */
static uint32_t fr_trgo_ccev(TIM_TypeDef *t, uint32_t n);      /* the chip's compare-match (DN) event of ST channel n, 0 when the timer has no such compare channel */
static uint32_t fr_trgo_rep(TIM_TypeDef *t);                   /* the handle's RepetitionCounter, 0 when the timer has no handle yet */
static uint32_t fr_trgo_pwm2(TIM_TypeDef *t, uint32_t n);      /* 1 when the program wrote OCMode PWM2 for ST channel n */

#if !defined(FR_SMALL) || defined(FR_WANT_ADC_TRIG)
/* 0 software start, 1 a timer output (d filled), -1 a trigger the layer cannot route */
static int fr_adct_decode(const ADC_HandleTypeDef *h, fr_adct_t *d) {
  uint32_t v = h->Init.ExternalTrigConv, e = h->Init.ExternalTrigConvEdge, ed = 0;
  if (e == ADC_EXTERNALTRIGCONVEDGE_RISING || e == ADC_EXTERNALTRIG_EDGE_RISING) ed = 1;
  else if (e == ADC_EXTERNALTRIGCONVEDGE_FALLING || e == ADC_EXTERNALTRIG_EDGE_FALLING) ed = 2;
  else if (e == ADC_EXTERNALTRIGCONVEDGE_RISINGFALLING || e == ADC_EXTERNALTRIG_EDGE_RISINGFALLING) ed = 3;
  if (!ed || v == ADC_SOFTWARE_START) return 0;
  d->ed = (uint8_t)ed; d->n = 0;
#define FR_T(tim, w, k, ...) do { const uint32_t nm[] = { __VA_ARGS__ }; for (unsigned i = 0; i < sizeof nm / sizeof nm[0]; i++) if (v == nm[i]) { d->t = (tim); d->which = (w); d->n = (k); return 1; } } while (0)
  FR_T(TIM1, 0, 0, ADC_EXTERNALTRIG_T1_TRGO, ADC_EXTERNALTRIGCONV_T1_TRGO);
  FR_T(TIM1, 1, 0, ADC_EXTERNALTRIG_T1_TRGO2);
  FR_T(TIM2, 0, 0, ADC_EXTERNALTRIG_T2_TRGO, ADC_EXTERNALTRIG2_T2_TRGO, ADC_EXTERNALTRIGCONV_T2_TRGO);
  FR_T(TIM3, 0, 0, ADC_EXTERNALTRIG_T3_TRGO, ADC_EXTERNALTRIGCONV_T3_TRGO);
  FR_T(TIM4, 0, 0, ADC_EXTERNALTRIG_T4_TRGO, ADC_EXTERNALTRIGCONV_T4_TRGO);
  FR_T(TIM6, 0, 0, ADC_EXTERNALTRIG_T6_TRGO, ADC_EXTERNALTRIG0_T6_TRGO, ADC_EXTERNALTRIGCONV_T6_TRGO);
  FR_T(TIM7, 0, 0, ADC_EXTERNALTRIG_T7_TRGO);
  FR_T(TIM8, 0, 0, ADC_EXTERNALTRIG_T8_TRGO, ADC_EXTERNALTRIGCONV_T8_TRGO);
  FR_T(TIM8, 1, 0, ADC_EXTERNALTRIG_T8_TRGO2);
  FR_T(TIM9, 0, 0, ADC_EXTERNALTRIG_T9_TRGO, ADC_EXTERNALTRIGCONV_T9_TRGO);
  FR_T(TIM15, 0, 0, ADC_EXTERNALTRIG_T15_TRGO, ADC_EXTERNALTRIGCONV_T15_TRGO);
  FR_T(TIM1, 2, 0, ADC_EXTERNALTRIG_T1_CC1, ADC_EXTERNALTRIGCONV_T1_CC1);
  FR_T(TIM1, 2, 1, ADC_EXTERNALTRIG_T1_CC2, ADC_EXTERNALTRIGCONV_T1_CC2);
  FR_T(TIM1, 2, 2, ADC_EXTERNALTRIG_T1_CC3, ADC_EXTERNALTRIGCONV_T1_CC3);
  FR_T(TIM1, 2, 3, ADC_EXTERNALTRIG_T1_CC4, ADC_EXTERNALTRIGCONV_T1_CC4);
  FR_T(TIM2, 2, 0, ADC_EXTERNALTRIG_T2_CC1);
  FR_T(TIM2, 2, 1, ADC_EXTERNALTRIG_T2_CC2, ADC_EXTERNALTRIGCONV_T2_CC2);
  FR_T(TIM2, 2, 2, ADC_EXTERNALTRIG_T2_CC3, ADC_EXTERNALTRIGCONV_T2_CC3);
  FR_T(TIM2, 2, 3, ADC_EXTERNALTRIG_T2_CC4, ADC_EXTERNALTRIGCONV_T2_CC4);
  FR_T(TIM3, 2, 0, ADC_EXTERNALTRIG_T3_CC1, ADC_EXTERNALTRIGCONV_T3_CC1);
  FR_T(TIM3, 2, 2, ADC_EXTERNALTRIG_T3_CC3, ADC_EXTERNALTRIGCONV_T3_CC3);
  FR_T(TIM3, 2, 3, ADC_EXTERNALTRIG_T3_CC4);
  FR_T(TIM4, 2, 0, ADC_EXTERNALTRIG_T4_CC1);
  FR_T(TIM4, 2, 3, ADC_EXTERNALTRIG_T4_CC4, ADC_EXTERNALTRIGCONV_T4_CC4);
  FR_T(TIM5, 2, 0, ADC_EXTERNALTRIGCONV_T5_CC1);
  FR_T(TIM5, 2, 1, ADC_EXTERNALTRIGCONV_T5_CC2);
  FR_T(TIM5, 2, 2, ADC_EXTERNALTRIGCONV_T5_CC3);
  FR_T(TIM8, 2, 0, ADC_EXTERNALTRIG_T8_CC1, ADC_EXTERNALTRIGCONV_T8_CC1);
  FR_T(TIM9, 2, 1, ADC_EXTERNALTRIG_T9_CC2, ADC_EXTERNALTRIGCONV_T9_CC2);
#undef FR_T
  return -1;
}
/* the chip events that stand for the trigger, or HAL_ERROR when the timer's selection has none */
static HAL_StatusTypeDef fr_adct_mask(const fr_adct_t *d, uint32_t *mask) {
  TIM_TypeDef *t = d->t; uint32_t n = d->n, ev, m;
  if (!fr_trgo_known(t)) return HAL_ERROR;
  if (d->which != 2u) {
    uint8_t sel = fr_trgo_get(t, d->which);
    n = sel & 3u;
    if ((sel >> 2) == 1u) { if (fr_trgo_rep(t)) return HAL_ERROR; *mask = DL_TIMER_EVENT_ZERO_EVENT; return HAL_OK; }   /* UPDATE: a repetition counter would make ST's update slower than the chip's zero event */
    if ((sel >> 2) == 2u) { ev = fr_trgo_ccev(t, n); if (!ev) return HAL_ERROR; *mask = ev; return HAL_OK; }          /* OC1: the compare-match pulse */
    if ((sel >> 2) != 3u) return HAL_ERROR;                                                                          /* RESET, ENABLE, ENCODER_CLK, OC5REF, OC6REF: no event */
  }
  ev = fr_trgo_ccev(t, n);
  if (!ev) return HAL_ERROR;
  { uint32_t p2 = fr_trgo_pwm2(t, n), rise = p2 ? ev : DL_TIMER_EVENT_ZERO_EVENT, fall = p2 ? DL_TIMER_EVENT_ZERO_EVENT : ev;   /* OCxREF: high from the update to the compare match in PWM mode 1, the reverse in mode 2 */
    m = ((d->ed & 1u) ? rise : 0u) | ((d->ed & 2u) ? fall : 0u); }
  *mask = m; return HAL_OK;
}
/* publish the timer's event on the channel and subscribe the ADC to it */
static HAL_StatusTypeDef fr_adct_arm(ADC_HandleTypeDef *h, const fr_adct_t *d) {
  uint32_t m; HAL_StatusTypeDef s = fr_adct_mask(d, &m);
  if (s != HAL_OK) return s;
  DL_Timer_setPublisherChanID(d->t, DL_TIMER_PUBLISHER_INDEX_0, FR_ADC_EVT_CH);
  DL_Timer_enableEvent(d->t, DL_TIMER_EVENT_ROUTE_1, m);
  DL_ADC12_setSubscriberChanID(h->Instance, FR_ADC_EVT_CH);
  return HAL_OK;
}
/* a stopped ADC takes no more events: the subscriber is cut and the timer stops publishing what the arm enabled */
static void fr_adct_disarm(ADC_HandleTypeDef *h, const fr_adct_t *d) {
  uint32_t m;
  DL_ADC12_setSubscriberChanID(h->Instance, 0u);
  if (fr_adct_mask(d, &m) == HAL_OK) DL_Timer_disableEvent(d->t, DL_TIMER_EVENT_ROUTE_1, m);
}
#else
static int fr_adct_decode(const ADC_HandleTypeDef *h, fr_adct_t *d) {   /* a small board whose program never selects a trigger output: a timer trigger is refused, not run as a software start */
  uint32_t e = h->Init.ExternalTrigConvEdge; (void)d;
  if ((e == ADC_EXTERNALTRIGCONVEDGE_RISING || e == ADC_EXTERNALTRIG_EDGE_RISING || e == ADC_EXTERNALTRIGCONVEDGE_FALLING || e == ADC_EXTERNALTRIG_EDGE_FALLING ||
       e == ADC_EXTERNALTRIGCONVEDGE_RISINGFALLING || e == ADC_EXTERNALTRIG_EDGE_RISINGFALLING) && h->Init.ExternalTrigConv != ADC_SOFTWARE_START) return -1;
  return 0;
}
static HAL_StatusTypeDef fr_adct_arm(ADC_HandleTypeDef *h, const fr_adct_t *d) { (void)h; (void)d; return HAL_ERROR; }
static void fr_adct_disarm(ADC_HandleTypeDef *h, const fr_adct_t *d) { (void)h; (void)d; }
#endif
static DL_ADC12_TRIG_SRC fr_adct_src(const ADC_HandleTypeDef *h) { fr_adct_t d; return fr_adct_decode(h, &d) > 0 ? DL_ADC12_TRIG_SRC_EVENT : DL_ADC12_TRIG_SRC_SOFTWARE; }

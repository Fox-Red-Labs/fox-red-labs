/* STM32 HAL injected ADC conversions: HAL_ADCEx_InjectedConfigChannel, _InjectedStart, _InjectedStart_IT, _InjectedStop, _InjectedStop_IT, _InjectedPollForConversion,
   _InjectedGetValue and the weak HAL_ADCEx_InjectedConvCpltCallback. Included by stm32_hal_mspm0.c in the ADC section (every chip but the LP-MSPM0G5187 and the MSPM33, which
   return HAL_ERROR from the config call), only when the program calls one of these names (build.sh passes -DFR_WANT_INJ=1); the hook macros are empty otherwise.
   Expectation: port/EXPECTATION-encoder-injected-2026-12-11.txt. Builds only until three board runs pass.

   ST: an injected group of up to four conversions has its own trigger (a timer, usually at the PWM centre), preempts the regular group and keeps its results in JDR1 to JDR4.
   The chip's ADC12 has one sequence window, one trigger source and no preemption, so the group is built from what it has (dl_adc12.h):
     memories      the injected ranks take the top of the 12 conversion memories (rank r of n: MEM(12 - n + r - 1)) on sample timer 1 (SCOMP1, DL_ADC12_setSampleTime1), so the regular
                   sample time (timer 0) is untouched; the pad and channel come from the layer's own HAL_ADC_ConfigChannel
     software start HAL_ADCEx_InjectedStart: the injected window runs on the software trigger; when it is done the regular window and trigger are put back. A regular conversion
                   in progress is waited for, not cut
     timer start   ExternalTrigInjecConv names a timer output with an edge: the timer's event (event channel FR_ADC_EVT_CH, stm32_hal_adc_trig.inc) starts one injected sequence per event.
                   The group then owns the converter: HAL_ADC_Start, _Start_IT and HAL_ADC_ConfigChannel on that ADC return HAL_ERROR until HAL_ADCEx_InjectedStop
   HAL_ERROR: more than four ranks, a rank outside 1 to 4, regular ranks that reach the injected memories, an offset, discontinuous or queued injected mode, oversampling,
   AutoInjectedConv, differential input, a trigger the layer cannot route, a regular group that is timer-started or busy when the injected timer start is made,
   a second ADC handle while one group exists. */
#ifdef FR_WANT_INJ
#define FR_INJ_TOP 12u                    /* conversion memories every device has: MEM0 to MEM11 */
static struct { ADC_HandleTypeDef *h; uint8_t n, got, base, timer, run; uint32_t flag, scomp1; fr_adct_t td; } g_inj;
static uint8_t g_inj_internal;            /* set while the layer calls HAL_ADC_ConfigChannel for an injected rank */
static int fr_inj_busy(ADC_HandleTypeDef *h) { return !g_inj_internal && g_inj.timer && g_inj.h == h; }
#define FR_INJ_GUARD(h) if (fr_inj_busy(h)) return HAL_ERROR;
static int fr_inj_irq(ADC12_Regs *a, uint32_t st);
#define FR_INJ_IRQ(a, st) if (fr_inj_irq((a), (st))) return;
static uint32_t inj_slot(uint32_t rank) { return g_inj.base + rank - 1u; }   /* ranks are 1 to n */
static uint32_t inj_rank(uint32_t v) {
  return v == ADC_INJECTED_RANK_1 ? 1u : v == ADC_INJECTED_RANK_2 ? 2u : v == ADC_INJECTED_RANK_3 ? 3u : v == ADC_INJECTED_RANK_4 ? 4u : 0u;
}
/* the regular window and trigger, as HAL_ADC_ConfigChannel writes them */
static void inj_reg_window(ADC_HandleTypeDef *h) {
  DL_ADC12_disableConversions(h->Instance);
  if (!h->fr_n) return;
  DL_ADC12_initSeqSample(h->Instance, DL_ADC12_REPEAT_MODE_DISABLED, DL_ADC12_SAMPLING_SOURCE_AUTO, fr_adct_src(h),
      DL_ADC12_SEQ_START_ADDR_00, ((uint32_t)(h->fr_n - 1u) << ADC12_CTL2_ENDADD_OFS), DL_ADC12_SAMP_CONV_RES_12_BIT, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);
  DL_ADC12_enableConversions(h->Instance);
}
static void inj_wait_idle(ADC_HandleTypeDef *h) { for (uint32_t k = 0; k < 200000u && (DL_ADC12_getStatus(h->Instance) & ADC12_STATUS_BUSY_ACTIVE); k++) { } }
/* the injected window: the group's memories on the trigger given */
static void inj_window(ADC_HandleTypeDef *h, DL_ADC12_TRIG_SRC src) {
  DL_ADC12_disableConversions(h->Instance);
  DL_ADC12_initSeqSample(h->Instance, DL_ADC12_REPEAT_MODE_DISABLED, DL_ADC12_SAMPLING_SOURCE_AUTO, src,
      ((uint32_t)g_inj.base << ADC12_CTL2_STARTADD_OFS), ((uint32_t)(g_inj.base + g_inj.n - 1u) << ADC12_CTL2_ENDADD_OFS), DL_ADC12_SAMP_CONV_RES_12_BIT, DL_ADC12_SAMP_CONV_DATA_FORMAT_UNSIGNED);
  DL_ADC12_setSampleTime1(h->Instance, (uint16_t)g_inj.scomp1);
  DL_ADC12_enableConversions(h->Instance);
}
__weak void HAL_ADCEx_InjectedConvCpltCallback(ADC_HandleTypeDef *h) { (void)h; }

/* 0 software start, 1 a timer output (d filled), -1 one the layer cannot route */
static int inj_decode(const ADC_InjectionConfTypeDef *c, fr_adct_t *d) {
  uint32_t v = c->ExternalTrigInjecConv, e = c->ExternalTrigInjecConvEdge, ed = 0;
  if (e == ADC_EXTERNALTRIGINJECCONVEDGE_RISING || e == ADC_EXTERNALTRIGINJECCONV_EDGE_RISING) ed = 1;
  else if (e == ADC_EXTERNALTRIGINJECCONVEDGE_FALLING || e == ADC_EXTERNALTRIGINJECCONV_EDGE_FALLING) ed = 2;
  else if (e == ADC_EXTERNALTRIGINJECCONVEDGE_RISINGFALLING || e == ADC_EXTERNALTRIGINJECCONV_EDGE_RISINGFALLING) ed = 3;
  if (!ed || v == ADC_INJECTED_SOFTWARE_START) return 0;
  d->ed = (uint8_t)ed; d->n = 0;
#define FR_J(tim, w, k, ...) do { const uint32_t nm[] = { __VA_ARGS__ }; for (unsigned i = 0; i < sizeof nm / sizeof nm[0]; i++) if (v == nm[i]) { d->t = (tim); d->which = (w); d->n = (k); return 1; } } while (0)
  FR_J(TIM1, 0, 0, ADC_EXTERNALTRIGINJEC_T1_TRGO, ADC_EXTERNALTRIGINJECCONV_T1_TRGO);
  FR_J(TIM1, 1, 0, ADC_EXTERNALTRIGINJEC_T1_TRGO2);
  FR_J(TIM1, 2, 3, ADC_EXTERNALTRIGINJEC_T1_CC4, ADC_EXTERNALTRIGINJECCONV_T1_CC4);
  FR_J(TIM2, 0, 0, ADC_EXTERNALTRIGINJEC_T2_TRGO, ADC_EXTERNALTRIGINJECCONV_T2_TRGO);
  FR_J(TIM3, 0, 0, ADC_EXTERNALTRIGINJEC_T3_TRGO);
  FR_J(TIM4, 0, 0, ADC_EXTERNALTRIGINJEC_T4_TRGO, ADC_EXTERNALTRIGINJECCONV_T4_TRGO);
  FR_J(TIM6, 0, 0, ADC_EXTERNALTRIGINJEC_T6_TRGO);
  FR_J(TIM7, 0, 0, ADC_EXTERNALTRIGINJEC_T7_TRGO);
  FR_J(TIM8, 0, 0, ADC_EXTERNALTRIGINJEC_T8_TRGO);
  FR_J(TIM8, 1, 0, ADC_EXTERNALTRIGINJEC_T8_TRGO2);
  FR_J(TIM9, 0, 0, ADC_EXTERNALTRIGINJEC_T9_TRGO);
  FR_J(TIM15, 0, 0, ADC_EXTERNALTRIGINJEC_T15_TRGO);
#undef FR_J
  return -1;
}

HAL_StatusTypeDef HAL_ADCEx_InjectedConfigChannel(ADC_HandleTypeDef *h, ADC_InjectionConfTypeDef *c) {
  if (!h || !c) return HAL_ERROR;
  uint32_t rank = inj_rank(c->InjectedRank), n = c->InjectedNbrOfConversion;
  if (!rank || n < 1u || n > 4u || rank > n) return HAL_ERROR;
  if (c->InjectedOffset != 0u || c->InjectedDiscontinuousConvMode == ENABLE || c->QueueInjectedContext == ENABLE || c->InjecOversamplingMode == ENABLE || c->AutoInjectedConv == ENABLE) return HAL_ERROR;
  if (c->InjectedSingleDiff == ADC_DIFFERENTIAL_ENDED) return HAL_ERROR;
  if (g_inj.h && g_inj.h != h) return HAL_ERROR;                                       /* one injected group, on one handle */
  if (g_inj.timer || g_inj.flag) return HAL_ERROR;                                     /* stop the running group before changing it */
  if (h->fr_n > FR_INJ_TOP - n) return HAL_ERROR;                                      /* the regular ranks would reach the injected memories */
  fr_adct_t d; int tr = inj_decode(c, &d);
  if (tr < 0) return HAL_ERROR;
  if (g_inj.h != h || g_inj.n != n || rank == 1u) { g_inj.got = 0; g_inj.scomp1 = 0; }
  g_inj.h = h; g_inj.n = (uint8_t)n; g_inj.base = (uint8_t)(FR_INJ_TOP - n);
  uint32_t slot = inj_slot(rank);
  /* the pad and the chip channel are the regular call's work; it also moves the regular rank count and sample time 0, which are put back below */
  ADC_ChannelConfTypeDef cc = { 0 };
  cc.Channel = c->InjectedChannel; cc.Rank = slot + 1u; cc.SamplingTime = c->InjectedSamplingTime;
  uint8_t sv_n = h->fr_n, sv_p = h->fr_next; uint32_t sv_s0 = DL_ADC12_getSampleTime0(h->Instance) - 1u;
  g_inj_internal = 1; HAL_StatusTypeDef s = HAL_ADC_ConfigChannel(h, &cc); g_inj_internal = 0;
  h->fr_n = sv_n; h->fr_next = sv_p; DL_ADC12_setSampleTime0(h->Instance, (uint16_t)sv_s0);
  if (s != HAL_OK) { inj_reg_window(h); return s; }
  h->Instance->ULLMEM.MEMCTL[slot] = (h->Instance->ULLMEM.MEMCTL[slot] & ~ADC12_MEMCTL_STIME_MASK) | ADC12_MEMCTL_STIME_SEL_SCOMP1;
  { uint32_t st = c->InjectedSamplingTime ? c->InjectedSamplingTime : ADC_SAMPLETIME_DEFAULT;       /* the regular call's rule, and its 1,600 clock minimum for the sensor */
    if (c->InjectedChannel == ADC_CHANNEL_TEMPSENSOR && st < 1600u) st = 1600u;
    if (st > g_inj.scomp1) g_inj.scomp1 = st; }
  g_inj.got |= (uint8_t)(1u << (rank - 1u));
  g_inj.run = tr > 0 ? 2u : 0u;                                                        /* run 2: the group is timer-triggered once started */
  if (tr > 0) g_inj.td = d;
  inj_reg_window(h);                                                                   /* the regular call left the window at the injected memory */
  return HAL_OK;
}
static HAL_StatusTypeDef inj_start(ADC_HandleTypeDef *h, int it) {
  if (!h || g_inj.h != h || !g_inj.n || g_inj.got != (uint8_t)((1u << g_inj.n) - 1u)) return HAL_ERROR;
  uint32_t lf = (uint32_t)DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED << (g_inj.base + g_inj.n - 1u);
  if (g_inj.run == 2u) {                                                               /* timer start */
    fr_adct_t rd;
    if (g_inj.timer) return HAL_ERROR;
    if (fr_adct_decode(h, &rd) > 0 || (DL_ADC12_getStatus(h->Instance) & ADC12_STATUS_BUSY_ACTIVE)) return HAL_ERROR;
    HAL_StatusTypeDef s = fr_adct_arm(h, &g_inj.td);
    if (s != HAL_OK) return s;
    g_inj.flag = lf;
    inj_window(h, DL_ADC12_TRIG_SRC_EVENT);
    DL_ADC12_clearInterruptStatus(h->Instance, 0xFFFFFFFFu);
    if (it) { DL_ADC12_enableInterrupt(h->Instance, lf); adc_irq_on(h); g_adc = h; }
    g_inj.timer = 1;
    return HAL_OK;
  }
  g_inj.flag = lf;
  inj_wait_idle(h);                                                                    /* a regular conversion in progress finishes first */
  inj_window(h, DL_ADC12_TRIG_SRC_SOFTWARE);
  DL_ADC12_clearInterruptStatus(h->Instance, 0xFFFFFFFFu);
  if (it) { DL_ADC12_enableInterrupt(h->Instance, lf); adc_irq_on(h); }
  g_adc = h;
  DL_ADC12_startConversion(h->Instance);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_ADCEx_InjectedStart(ADC_HandleTypeDef *h) { return inj_start(h, 0); }
HAL_StatusTypeDef HAL_ADCEx_InjectedStart_IT(ADC_HandleTypeDef *h) { return inj_start(h, 1); }
HAL_StatusTypeDef HAL_ADCEx_InjectedPollForConversion(ADC_HandleTypeDef *h, uint32_t to) {
  if (!h || g_inj.h != h || !g_inj.flag) return HAL_ERROR;
  uint32_t t0 = uwTick;
  while (!DL_ADC12_getRawInterruptStatus(h->Instance, g_inj.flag)) if (timed_out(t0, to)) return HAL_TIMEOUT;
  inj_wait_idle(h);
  DL_ADC12_clearInterruptStatus(h->Instance, g_inj.flag);
  if (g_inj.timer) DL_ADC12_enableConversions(h->Instance);                            /* a finished sequence clears the enable bit: ready for the next event */
  else { inj_reg_window(h); g_inj.flag = 0; }                                          /* the software window is spent: the regular one comes back */
  return HAL_OK;
}
uint32_t HAL_ADCEx_InjectedGetValue(ADC_HandleTypeDef *h, uint32_t rank) {
  uint32_t r = inj_rank(rank);
  if (!h || !r || r > g_inj.n) return 0u;
  return DL_ADC12_getMemResult(h->Instance, (DL_ADC12_MEM_IDX)inj_slot(r));
}
HAL_StatusTypeDef HAL_ADCEx_InjectedStop(ADC_HandleTypeDef *h) {
  if (!h || g_inj.h != h) return HAL_ERROR;
  if (g_inj.timer) { fr_adct_disarm(h, &g_inj.td); DL_ADC12_stopConversion(h->Instance); DL_ADC12_disableConversions(h->Instance); g_inj.timer = 0; }
  else inj_wait_idle(h);
  DL_ADC12_disableInterrupt(h->Instance, g_inj.flag);
  DL_ADC12_clearInterruptStatus(h->Instance, g_inj.flag);
  g_inj.flag = 0;
  inj_reg_window(h);
  return HAL_OK;
}
HAL_StatusTypeDef HAL_ADCEx_InjectedStop_IT(ADC_HandleTypeDef *h) { return HAL_ADCEx_InjectedStop(h); }
/* the ADC interrupt: the injected group's last memory loaded; the regular callback is not called for it */
static int fr_inj_irq(ADC12_Regs *a, uint32_t st) {
  if (!g_inj.h || (ADC12_Regs *)g_inj.h->Instance != a || !g_inj.flag || !(st & g_inj.flag)) return 0;
  if (g_inj.timer) DL_ADC12_enableConversions(a);
  else { inj_reg_window(g_inj.h); g_inj.flag = 0; }
  HAL_ADCEx_InjectedConvCpltCallback(g_inj.h);
  return 1;
}
#else
#define FR_INJ_GUARD(h)
#define FR_INJ_IRQ(a, st)
#endif

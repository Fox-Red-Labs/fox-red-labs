/* STM32 HAL timer extensions: the trigger output (HAL_TIMEx_MasterConfigSynchronization), dead time and break (HAL_TIMEx_ConfigBreakDeadTime) and the
   complementary output (HAL_TIMEx_PWMN_Start). Included by stm32_hal_mspm0.c after the timer code, for every chip but the MSPM33 (whose calls are in stm32_hal_extra.c).
   Expectation and the full mapping: port/EXPECTATION-trgo-deadtime-2026-12-11.txt. Builds only until three board runs pass.

   Trigger output. The call stores the program's choice for the chip timer and returns HAL_OK for every value; the event itself is routed when an ADC that names this
   timer's trigger is started (stm32_hal_adc_trig.inc), and that is where a choice the chip cannot route returns HAL_ERROR.

   Dead time. ST's DeadTime is the DTG byte of TIMx_BDTR. Its decode (STM32 reference manual, DTG[7:0]):
     DTG[7:5] 0xx   DT = DTG[7:0]            x tDTS
     DTG[7:5] 10x   DT = (64 + DTG[5:0]) x 2  x tDTS
     DTG[7:5] 110   DT = (32 + DTG[4:0]) x 8  x tDTS
     DTG[7:5] 111   DT = (32 + DTG[4:0]) x 16 x tDTS
   tDTS is the timer clock period times ClockDivision (1, 2 or 4). The chip's dead band counts timer clock cycles (DL_Timer_setDeadBand, 0 to 4095, one value for
   the rising and the falling delay), so the count is ST's count times num / den of fr_clk_tim_scale (the real timer clock over the one the program believes),
   rounded up. More than 4095 returns HAL_ERROR; a shorter time than ST's is never written. Dead band exists on the advanced timer (TIMA) only. */

/* ---- trigger output ---- */
#ifdef FR_ST_TIM_ROUTES
#define FR_TRGO_N (sizeof fr_st_tim_routes / sizeof fr_st_tim_routes[0])
#else
#define FR_TRGO_N 4
#endif
static uint8_t g_trgo[2][FR_TRGO_N];           /* per chip timer slot: TRGO and TRGO2 selection, kind << 2 | ST channel (0 none, 1 update, 2 compare pulse, 3 OCxREF) */

static int fr_trgo_known(TIM_TypeDef *t) { return tim_idx(t) >= 0; }
static uint8_t fr_trgo_get(TIM_TypeDef *t, int second) { int i = tim_idx(t); return i < 0 ? 0u : g_trgo[second ? 1 : 0][i]; }
static uint32_t fr_trgo_ccev(TIM_TypeDef *t, uint32_t n) {
  static const uint32_t ev[4] = { DL_TIMER_EVENT_CC0_DN_EVENT, DL_TIMER_EVENT_CC1_DN_EVENT, DL_TIMER_EVENT_CC2_DN_EVENT, DL_TIMER_EVENT_CC3_DN_EVENT };
  uint32_t idx = n;
  if (n > 3u) return 0u;
#ifdef FR_ST_TIM_ROUTES
  { const fr_st_tim_route_t *r = tim_rt(t); if (r && r->cc[n] != 0xFFu) idx = r->cc[n]; }
#endif
  return idx > (FR_TIM_FOUR_CC(t) ? 3u : 1u) ? 0u : ev[idx];
}
static uint32_t fr_trgo_rep(TIM_TypeDef *t) { int i = tim_idx(t); return (i >= 0 && g_tim[i]) ? g_tim[i]->Init.RepetitionCounter : 0u; }
static uint32_t fr_trgo_pwm2(TIM_TypeDef *t, uint32_t n) { int i = tim_idx(t); return (i >= 0 && g_tim[i] && n < 4u) ? (uint32_t)((g_tim[i]->fr_pwm2 >> n) & 1u) : 0u; }

static uint8_t trgo_code(uint32_t v, int second) {
  if (!second) {
    if (v == TIM_TRGO_UPDATE) return 1u << 2;
    if (v == TIM_TRGO_OC1) return (2u << 2) | 0u;
    if (v == TIM_TRGO_OC1REF) return (3u << 2) | 0u;
    if (v == TIM_TRGO_OC2REF) return (3u << 2) | 1u;
    if (v == TIM_TRGO_OC3REF) return (3u << 2) | 2u;
    if (v == TIM_TRGO_OC4REF) return (3u << 2) | 3u;
  } else {
    if (v == TIM_TRGO2_UPDATE) return 1u << 2;
    if (v == TIM_TRGO2_OC1) return (2u << 2) | 0u;
    if (v == TIM_TRGO2_OC1REF) return (3u << 2) | 0u;
    if (v == TIM_TRGO2_OC2REF) return (3u << 2) | 1u;
    if (v == TIM_TRGO2_OC3REF) return (3u << 2) | 2u;
    if (v == TIM_TRGO2_OC4REF) return (3u << 2) | 3u;
  }
  return 0u;                                    /* RESET, ENABLE, ENCODER_CLK, OC5REF, OC6REF and the combinations: no chip event stands for them */
}
HAL_StatusTypeDef HAL_TIMEx_MasterConfigSynchronization(TIM_HandleTypeDef *h, TIM_MasterConfigTypeDef *c) {
  int i = tim_idx(h->Instance);
  if (i >= 0) { g_trgo[0][i] = trgo_code(c->MasterOutputTrigger, 0); g_trgo[1][i] = trgo_code(c->MasterOutputTrigger2, 1); }
  return HAL_OK;
}

/* ---- dead time and break ---- */
static int fr_tim_adv(TIM_TypeDef *t) {         /* the advanced timer: dead band and complementary outputs. The L1306 has none (fr_small.h calls a TIMG1 "TIMA0") */
#ifdef TIMA0_BASE
  uint32_t b = (uint32_t)(uintptr_t)t;
  return b == (uint32_t)TIMA0_BASE
#ifdef TIMA1_BASE
      || b == (uint32_t)TIMA1_BASE
#endif
      ;
#else
  (void)t; return 0;
#endif
}
static uint32_t st_dtg_clocks(uint32_t dtg) {   /* ST's DTG byte as a count of tDTS */
  dtg &= 0xFFu;
  if (dtg < 0x80u) return dtg;
  if (dtg < 0xC0u) return (64u + (dtg & 0x3Fu)) * 2u;
  if (dtg < 0xE0u) return (32u + (dtg & 0x1Fu)) * 8u;
  return (32u + (dtg & 0x1Fu)) * 16u;
}
#ifdef FR_WANT_BRK
/* Break, off-state and lock (built when the program calls HAL_TIMEx_ConfigBreakDeadTime, _PWMN_Start, _OCN_Start or __HAL_TIM_MOE_ENABLE; expectation port/EXPECTATION-equivalents-2026-12-11.txt).
   The advanced timer's fault block (dl_timer.h: DL_Timer_setFaultConfig, DL_Timer_setFaultSourceConfig, DL_Timer_setFaultInputFilterConfig, DL_Timer_configFaultOutputAction,
   DL_Timer_configFaultCounter) stands for ST's break:
     BreakState / Break2State ENABLE  an external fault input (FAULT0 to FAULT2) as the source, active low for TIM_BREAKPOLARITY_LOW and active high for HIGH. The pad: the pin map's BKIN
                                      pad (route table, FR_ST_TIM_ROUTES_V2), or the fault input the build names (-DFR_BREAK_FAULT_N=0|1|2, -DFR_BREAK2_FAULT_N) whose pad the program places;
                                      with neither the call returns HAL_ERROR
     BreakFilter 1 to 15              the chip's filter on, 3, 5 or 8 samples (1 to 3, 4 to 8, 9 to 15): the sample clock is not stated, so the length only approximates ST's
     OffStateIDLEMode ENABLE          on a fault each output goes to its OCIdleState level (high or low); DISABLE releases it (high impedance)
     OffStateRunMode ENABLE           a stopped timer holds OCIdleState on the main output (the channel's idle value bit)
     AutomaticOutput ENABLE           the latch clears at the next zero event while the input is inactive; DISABLE keeps the fault until __HAL_TIM_MOE_ENABLE clears it
     LockLevel 1 to 3                 a software lock: the layer's own later calls that change a locked field return HAL_ERROR (ST's hardware ignores the write); registers written directly are not locked
   HAL_TIMEx_BreakCallback (Break2 when only the second input is enabled) runs from the timer vector on the fault interrupt. The counter keeps counting in a fault and resumes after it. */
#ifdef FR_BOARD_L1306                                           /* no advanced timer (fr_small.h calls a TIMG1 "TIMA0"): the fault calls are never reached (adv is 0 below) and the driver library does not carry them */
#define DL_Timer_setFaultSourceConfig(t, v) ((void)(t), (void)(v))
#define DL_Timer_setFaultInputFilterConfig(t, a, b, c) ((void)(t), (void)(a), (void)(b), (void)(c))
#define DL_Timer_configFaultOutputAction(t, a, b, c) ((void)(t), (void)(a), (void)(b), (void)(c))
#define DL_Timer_configFaultCounter(t, a, b) ((void)(t), (void)(a), (void)(b))
#define DL_Timer_setFaultConfig(t, v) ((void)(t), (void)(v))
#define DL_Timer_enableFaultInput(t) ((void)(t))
#define DL_Timer_disableFaultInput(t) ((void)(t))
#endif
static struct { uint8_t lock, brk, brk2, ossi, ossr, aoe, seen, idle, nidle, pol, npol; } g_brk[FR_TRGO_N];   /* per chip timer slot; seen, idle, nidle, pol, npol: one bit per ST channel */

static int fr_brk_pad(TIM_TypeDef *t, int second, uint8_t *n, uint32_t *cm, uint32_t *pf, uint32_t *pin) {   /* the fault input of break (0) or break 2 (1): 1 and the chip input number when known */
  *cm = 0xFFu; *pf = 0u; *pin = 0u;
#if defined(FR_ST_TIM_ROUTES) && defined(FR_ST_TIM_ROUTES_V2)
  { const fr_st_tim_route_t *r = tim_rt(t); if (!second && r && r->brk_n != 0xFFu) { *n = r->brk_n; *cm = r->brk_cm; *pf = r->brk_pf; *pin = r->brk_pin; return 1; } }   /* the pin map's BKIN pad */
#endif
#ifdef FR_BREAK_FAULT_N
  if (!second) { *n = (uint8_t)FR_BREAK_FAULT_N; return 1; }                                              /* the build names the fault input; the program places its pad */
#endif
#ifdef FR_BREAK2_FAULT_N
  if (second) { *n = (uint8_t)FR_BREAK2_FAULT_N; return 1; }
#endif
  (void)t; (void)n; (void)second; return 0;
}
static uint32_t fr_brk_src(uint32_t n, int low) {
  return n == 0u ? (low ? DL_TIMER_FAULT_SOURCE_EXTERNAL_0_SENSE_LOW : DL_TIMER_FAULT_SOURCE_EXTERNAL_0_SENSE_HIGH)
       : n == 1u ? (low ? DL_TIMER_FAULT_SOURCE_EXTERNAL_1_SENSE_LOW : DL_TIMER_FAULT_SOURCE_EXTERNAL_1_SENSE_HIGH)
                 : (low ? DL_TIMER_FAULT_SOURCE_EXTERNAL_2_SENSE_LOW : DL_TIMER_FAULT_SOURCE_EXTERNAL_2_SENSE_HIGH);
}
static void fr_brk_ch(TIM_HandleTypeDef *h, int i, uint32_t n) {   /* idle value and fault entry action of ST channel n, from what the program configured */
  TIM_TypeDef *t = h->Instance; uint32_t idx = tim_cc(h, n << 2), r = DL_Timer_getCaptureCompareOutCtl(t, (DL_TIMER_CC_INDEX)idx), hi = (g_brk[i].idle >> n) & 1u;
  if (!((g_brk[i].seen >> n) & 1u)) return;
  DL_Timer_setCaptureCompareOutCtl(t, g_brk[i].ossr ? (hi ? DL_TIMER_CC_OCTL_INIT_VAL_HIGH : DL_TIMER_CC_OCTL_INIT_VAL_LOW) : DL_TIMER_CC_OCTL_INIT_VAL_LOW,
      r & GPTIMER_OCTL_01_CCPOINV_MASK, r & GPTIMER_OCTL_01_CCPO_MASK, (DL_TIMER_CC_INDEX)idx);
  if (g_brk[i].brk || g_brk[i].brk2)
    DL_Timer_configFaultOutputAction(t, g_brk[i].ossi ? (hi ? DL_TIMER_FAULT_ENTRY_CCP_HIGH : DL_TIMER_FAULT_ENTRY_CCP_LOW) : DL_TIMER_FAULT_ENTRY_CCP_HIGHZ, DL_TIMER_FAULT_EXIT_CCP_DISABLED, (DL_TIMER_CC_INDEX)idx);
  else DL_Timer_configFaultOutputAction(t, DL_TIMER_FAULT_ENTRY_CCP_DISABLED, DL_TIMER_FAULT_EXIT_CCP_DISABLED, (DL_TIMER_CC_INDEX)idx);
}
static HAL_StatusTypeDef fr_brk_oc(TIM_HandleTypeDef *h, uint32_t ch, const TIM_OC_InitTypeDef *oc) {   /* called by HAL_TIM_PWM_ConfigChannel before it writes: the lock check, then the record */
  int i = tim_idx(h->Instance); uint32_t n = (ch >> 2) & 3u, b = 1u << n, idle = oc->OCIdleState == TIM_OCIDLESTATE_SET, nidle = oc->OCNIdleState == TIM_OCNIDLESTATE_SET;
  uint32_t pol = oc->OCPolarity != TIM_OCPOLARITY_HIGH, npol = oc->OCNPolarity == TIM_OCNPOLARITY_LOW;
  if (i < 0) return HAL_OK;
  if (g_brk[i].lock >= 3u) return HAL_ERROR;                                                      /* lock level 3: the output compare mode and its preload are locked */
  if ((g_brk[i].seen & b) && g_brk[i].lock >= 1u && (((g_brk[i].idle >> n) & 1u) != idle || ((g_brk[i].nidle >> n) & 1u) != nidle)) return HAL_ERROR;   /* level 1: the idle states */
  if ((g_brk[i].seen & b) && g_brk[i].lock >= 2u && (((g_brk[i].pol >> n) & 1u) != pol || ((g_brk[i].npol >> n) & 1u) != npol)) return HAL_ERROR;       /* level 2: the polarities */
  g_brk[i].seen |= (uint8_t)b;
  g_brk[i].idle = (uint8_t)(idle ? g_brk[i].idle | b : g_brk[i].idle & ~b); g_brk[i].nidle = (uint8_t)(nidle ? g_brk[i].nidle | b : g_brk[i].nidle & ~b);
  g_brk[i].pol = (uint8_t)(pol ? g_brk[i].pol | b : g_brk[i].pol & ~b); g_brk[i].npol = (uint8_t)(npol ? g_brk[i].npol | b : g_brk[i].npol & ~b);
  return HAL_OK;
}
static void fr_brk_after(TIM_HandleTypeDef *h, uint32_t ch) { int i = tim_idx(h->Instance); if (i >= 0) fr_brk_ch(h, i, (ch >> 2) & 3u); }   /* after ConfigChannel wrote the channel's output control */
static void fr_brk_reset(TIM_HandleTypeDef *h) {                  /* DeInit: the lock and the break state go, as after a reset of the timer */
  int i = tim_idx(h->Instance);
  if (i < 0) return;
  memset(&g_brk[i], 0, sizeof g_brk[i]);
#ifndef FR_BOARD_L1306
  if (fr_tim_adv(h->Instance)) { DL_Timer_disableInterrupt(h->Instance, DL_TIMER_INTERRUPT_FAULT_EVENT); DL_Timer_disableFaultInput(h->Instance); }
#endif
}
__weak void HAL_TIMEx_BreakCallback(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIMEx_Break2Callback(TIM_HandleTypeDef *h) { (void)h; }
static void fr_brk_irq(TIM_HandleTypeDef *h) {                    /* the fault interrupt (the read of the index cleared its flag) */
  int i = tim_idx(h->Instance);
  if (i >= 0 && !g_brk[i].aoe) { DL_Timer_disableInterrupt(h->Instance, DL_TIMER_INTERRUPT_FAULT_EVENT); h->Instance->CPU_INT.ISET = GPTIMER_CPU_INT_ISET_F_SET; }   /* a latched fault stays until MOE is enabled again: the flag is the latch */
  if (i >= 0 && !g_brk[i].brk && g_brk[i].brk2) HAL_TIMEx_Break2Callback(h); else HAL_TIMEx_BreakCallback(h);
}
void fr_tim_moe_enable(TIM_HandleTypeDef *h) {                   /* __HAL_TIM_MOE_ENABLE: releases a latched fault (ST sets MOE again; hardware keeps it clear while the break input is active) */
  int i = tim_idx(h->Instance);
  if (i < 0 || !(g_brk[i].brk || g_brk[i].brk2)) return;
  DL_Timer_clearInterruptStatus(h->Instance, DL_TIMER_INTERRUPT_FAULT_EVENT);
  DL_Timer_enableInterrupt(h->Instance, DL_TIMER_INTERRUPT_FAULT_EVENT);
}
HAL_StatusTypeDef HAL_TIMEx_ConfigBreakDeadTime(TIM_HandleTypeDef *h, TIM_BreakDeadTimeConfigTypeDef *c) {
  TIM_TypeDef *t = h->Instance; int i = tim_idx(t), adv = fr_tim_adv(t);
#ifdef FR_BOARD_L1306
  adv = 0;
#endif
  uint32_t clocks, num = 1u, den = 1u, ticks = 0u, n, lock = c->LockLevel == TIM_LOCKLEVEL_1 ? 1u : c->LockLevel == TIM_LOCKLEVEL_2 ? 2u : c->LockLevel == TIM_LOCKLEVEL_3 ? 3u : 0u;
  int brk = c->BreakState == TIM_BREAK_ENABLE, brk2 = c->Break2State == TIM_BREAK2_ENABLE, ossi = c->OffStateIDLEMode == TIM_OSSI_ENABLE, ossr = c->OffStateRunMode == TIM_OSSR_ENABLE;
  uint8_t n1 = 0, n2 = 0; uint32_t cm1, pf1, pn1, cm2, pf2, pn2;
  if (c->DeadTime > 0xFFu) return HAL_ERROR;
  if (i >= 0 && g_brk[i].lock) return HAL_ERROR;                                                          /* locked: ST's hardware would ignore the write */
  clocks = st_dtg_clocks(c->DeadTime);
  if (!adv) return (clocks || brk || brk2 || ossi || ossr || lock) ? HAL_ERROR : HAL_OK;                  /* only the advanced timer has a fault block and dead band; "none of it" is the same */
  if ((brk || brk2 || ossi || ossr || lock) && i < 0) return HAL_ERROR;                                    /* no state slot for this chip timer (a timer the pin map did not route) */
  if (brk && !fr_brk_pad(t, 0, &n1, &cm1, &pf1, &pn1)) return HAL_ERROR;                                   /* no fault pad known: a break would be a protection that is not there */
  if (brk2 && !fr_brk_pad(t, 1, &n2, &cm2, &pf2, &pn2)) return HAL_ERROR;
  if (brk && brk2 && n1 == n2) return HAL_ERROR;
  { uint32_t ckd = h->Init.ClockDivision == TIM_CLOCKDIVISION_DIV4 ? 4u : h->Init.ClockDivision == TIM_CLOCKDIVISION_DIV2 ? 2u : 1u; uint64_t tk;
    fr_clk_tim_scale(t, &num, &den);
    tk = ((uint64_t)clocks * ckd * num + den - 1u) / den;                                                  /* rounded up: never less than ST's */
    if (tk > 4095u) return HAL_ERROR;
    ticks = (uint32_t)tk; }
  DL_Timer_setDeadBand(t, (uint16_t)ticks, (uint16_t)ticks, DL_TIMER_DEAD_BAND_MODE_0);
  if (i >= 0) { g_brk[i].brk = (uint8_t)brk; g_brk[i].brk2 = (uint8_t)brk2; g_brk[i].ossi = (uint8_t)ossi; g_brk[i].ossr = (uint8_t)ossr; g_brk[i].aoe = (uint8_t)(c->AutomaticOutput == TIM_AUTOMATICOUTPUT_ENABLE); }
  if (brk || brk2) {
    uint32_t src = 0u, f = c->BreakFilter, fp;
    DL_Timer_disableFaultInput(t);
    if (brk) src |= fr_brk_src(n1, c->BreakPolarity == TIM_BREAKPOLARITY_LOW);
    if (brk2) src |= fr_brk_src(n2, c->Break2Polarity == TIM_BREAK2POLARITY_LOW);
    if (brk2 && !brk) f = c->Break2Filter; else if (brk2 && c->Break2Filter > f) f = c->Break2Filter;
    fp = f <= 3u ? DL_TIMER_FAULT_FILTER_FP_PER_3 : f <= 8u ? DL_TIMER_FAULT_FILTER_FP_PER_5 : DL_TIMER_FAULT_FILTER_FP_PER_8;
    DL_Timer_setFaultSourceConfig(t, src);
    DL_Timer_setFaultInputFilterConfig(t, f ? DL_TIMER_FAULT_FILTER_FILTERED : DL_TIMER_FAULT_FILTER_BYPASS, DL_TIMER_FAULT_FILTER_CPV_CONSEC_PER, fp);
    DL_Timer_configFaultCounter(t, DL_TIMER_FAULT_ENTRY_CTR_CONT_COUNT, DL_TIMER_FAULT_EXIT_CTR_RESUME);
    DL_Timer_setFaultConfig(t, DL_TIMER_FAULT_CONFIG_TFIM_DISABLED | (c->AutomaticOutput == TIM_AUTOMATICOUTPUT_ENABLE ? DL_TIMER_FAULT_CONFIG_FL_LATCH_Z_CLR : DL_TIMER_FAULT_CONFIG_FL_LATCH_SW_CLR) | DL_TIMER_FAULT_CONFIG_FI_DEPENDENT);
#if defined(FR_ST_TIM_ROUTES) && defined(FR_ST_TIM_ROUTES_V2)
    if (brk && cm1 != 0xFFu) DL_GPIO_initPeripheralInputFunctionFeatures(cm1, pf1, DL_GPIO_INVERSION_DISABLE, c->BreakPolarity == TIM_BREAKPOLARITY_LOW ? DL_GPIO_RESISTOR_PULL_UP : DL_GPIO_RESISTOR_PULL_DOWN, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
    if (brk2 && cm2 != 0xFFu) DL_GPIO_initPeripheralInputFunctionFeatures(cm2, pf2, DL_GPIO_INVERSION_DISABLE, c->Break2Polarity == TIM_BREAK2POLARITY_LOW ? DL_GPIO_RESISTOR_PULL_UP : DL_GPIO_RESISTOR_PULL_DOWN, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
#else
    (void)cm1; (void)pf1; (void)pn1; (void)cm2; (void)pf2; (void)pn2;
#endif
    DL_Timer_enableFaultInput(t);
    DL_Timer_clearInterruptStatus(t, DL_TIMER_INTERRUPT_FAULT_EVENT);
    DL_Timer_enableInterrupt(t, DL_TIMER_INTERRUPT_FAULT_EVENT);
    NVIC_EnableIRQ(tim_irq(t));
  } else if (i >= 0) {                                                                                      /* no break: the fault block goes quiet */
    DL_Timer_disableFaultInput(t); DL_Timer_setFaultSourceConfig(t, DL_TIMER_FAULT_SOURCE_EXTERNAL_0_DISABLE | DL_TIMER_FAULT_SOURCE_EXTERNAL_1_DISABLE | DL_TIMER_FAULT_SOURCE_EXTERNAL_2_DISABLE);
    DL_Timer_disableInterrupt(t, DL_TIMER_INTERRUPT_FAULT_EVENT);
  }
  if (i >= 0) for (n = 0; n < 4u; n++) fr_brk_ch(h, i, n);
  if (i >= 0) g_brk[i].lock = (uint8_t)lock;
  return HAL_OK;
}
#else
HAL_StatusTypeDef HAL_TIMEx_ConfigBreakDeadTime(TIM_HandleTypeDef *h, TIM_BreakDeadTimeConfigTypeDef *c) {
  uint32_t clocks;
  if (c->BreakState == TIM_BREAK_ENABLE || c->Break2State == TIM_BREAK2_ENABLE) return HAL_ERROR;                 /* no break input pad and no fault-entry action: a break is a protection that is not there */
  if (c->OffStateRunMode == TIM_OSSR_ENABLE || c->OffStateIDLEMode == TIM_OSSI_ENABLE) return HAL_ERROR;          /* the chip drives a stopped output low: it holds no chosen idle level and cannot float the pad */
  if (c->LockLevel == TIM_LOCKLEVEL_1 || c->LockLevel == TIM_LOCKLEVEL_2 || c->LockLevel == TIM_LOCKLEVEL_3) return HAL_ERROR;   /* no register lock */
  if (c->DeadTime > 0xFFu) return HAL_ERROR;
  clocks = st_dtg_clocks(c->DeadTime);
  if (!fr_tim_adv(h->Instance)) return clocks ? HAL_ERROR : HAL_OK;                                              /* no dead band here: only "none" is the same */
  {
    uint32_t num, den, ckd = h->Init.ClockDivision == TIM_CLOCKDIVISION_DIV4 ? 4u : h->Init.ClockDivision == TIM_CLOCKDIVISION_DIV2 ? 2u : 1u;
    uint64_t ticks;
    fr_clk_tim_scale(h->Instance, &num, &den);
    ticks = ((uint64_t)clocks * ckd * num + den - 1u) / den;                                                     /* rounded up: never less than ST's */
    if (ticks > 4095u) return HAL_ERROR;
    DL_Timer_setDeadBand(h->Instance, (uint16_t)ticks, (uint16_t)ticks, DL_TIMER_DEAD_BAND_MODE_0);
  }
  return HAL_OK;
}

#endif

/* ---- complementary output ---- */
#ifdef FR_WANT_BRK
/* CHxN: the chip's CCPx_CMPL output, from the dead band generator. OCNPolarity LOW: the pad's own inversion bit (IOMUX_PINCM_INV_ENABLE, dl_gpio.h DL_GPIO_initPeripheralOutputFunctionFeatures),
   which sits after the dead band generator, where ST's CCxNP sits, so the dead time stays between the two active states on the same edges (README, "Break, lock and the inverted
   complementary pad"). The pad comes from the pin map's CMPL route; without one the layer does not know it, HIGH polarity works (the program places the pad) and LOW returns HAL_ERROR. */
static HAL_StatusTypeDef tim_pwmn(TIM_HandleTypeDef *h, uint32_t ch, int on) {
  uint32_t n = ch >> 2, r; int low = (h->fr_ocn_low >> n) & 1u;
  if (n > 3u || !fr_tim_adv(h->Instance)) return HAL_ERROR;
#ifdef TIMA1_BASE
  if (n > (h->Instance == (TIM_TypeDef *)TIMA1_BASE ? 1u : 3u)) return HAL_ERROR;   /* TIMA1 has two complementary outputs */
#endif
#if defined(FR_ST_TIM_ROUTES)
#ifdef FR_ST_TIM_ROUTES_V2
  { const fr_st_tim_route_t *rt = tim_rt(h->Instance);
    if (on && (!rt || rt->cmpl_cm[n] == 0xFFu)) return HAL_ERROR;                    /* the pin map named no CHxN pad for this channel */
    if (on) {
      DL_GPIO_initPeripheralOutputFunctionFeatures(rt->cmpl_cm[n], rt->cmpl_pf[n], low ? DL_GPIO_INVERSION_ENABLE : DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_NONE, DL_GPIO_DRIVE_STRENGTH_LOW, DL_GPIO_HIZ_DISABLE);
      DL_GPIO_enableOutput(fr_route_gpio(rt->cmpl_pin[n]), 1u << (rt->cmpl_pin[n] & 31u));
      IOMUX->SECCFG.PINCM[rt->cmpl_cm[n]] |= IOMUX_PINCM_INENA_ENABLE;              /* the pad's own level can be read back */
    } }
#else
  (void)on; (void)low; (void)r; return HAL_ERROR;                                    /* a route table without CMPL pads (written by an older ioc2ti) */
#endif
#else
  if (on && low) return HAL_ERROR;                                                   /* no pin map: the pad where the inversion is made is not known */
#endif
  r = DL_Timer_getCaptureCompareOutCtl(h->Instance, (DL_TIMER_CC_INDEX)tim_cc(h, ch));
  DL_Timer_setCaptureCompareOutCtl(h->Instance, r & GPTIMER_OCTL_01_CCPIV_MASK, r & GPTIMER_OCTL_01_CCPOINV_MASK,
      on ? DL_TIMER_CC_OCTL_SRC_DEAD_BAND : DL_TIMER_CC_OCTL_SRC_FUNCVAL, (DL_TIMER_CC_INDEX)tim_cc(h, ch));
  if (on) { DL_Timer_setCCPDirection(h->Instance, DL_Timer_getCCPDirection(h->Instance) | (1u << tim_cc(h, ch))); DL_Timer_startCounter(h->Instance); }   /* ST's call enables CHxN and the counter */
  return HAL_OK;
}
#else
static HAL_StatusTypeDef tim_pwmn(TIM_HandleTypeDef *h, uint32_t ch, int on) {
#ifdef FR_ST_TIM_ROUTES
  (void)h; (void)ch; (void)on; return HAL_ERROR;                       /* the pin map names no CHxN pad */
#else
  uint32_t n = ch >> 2, r;
  if (n > 3u || !fr_tim_adv(h->Instance)) return HAL_ERROR;
#ifdef TIMA1_BASE
  if (n > (h->Instance == (TIM_TypeDef *)TIMA1_BASE ? 1u : 3u)) return HAL_ERROR;   /* TIMA1 has two complementary outputs */
#endif
  if (on && ((h->fr_ocn_low >> n) & 1u)) return HAL_ERROR;             /* the chip's complement has no polarity of its own */
  r = DL_Timer_getCaptureCompareOutCtl(h->Instance, (DL_TIMER_CC_INDEX)n);
  DL_Timer_setCaptureCompareOutCtl(h->Instance, r & GPTIMER_OCTL_01_CCPIV_MASK, r & GPTIMER_OCTL_01_CCPOINV_MASK,
      on ? DL_TIMER_CC_OCTL_SRC_DEAD_BAND : DL_TIMER_CC_OCTL_SRC_FUNCVAL, (DL_TIMER_CC_INDEX)n);
  if (on) { DL_Timer_setCCPDirection(h->Instance, DL_Timer_getCCPDirection(h->Instance) | (1u << n)); DL_Timer_startCounter(h->Instance); }   /* ST's call enables CHxN and the counter */
  return HAL_OK;
#endif
}
#endif
HAL_StatusTypeDef HAL_TIMEx_PWMN_Start(TIM_HandleTypeDef *h, uint32_t ch) { return tim_pwmn(h, ch, 1); }
HAL_StatusTypeDef HAL_TIMEx_PWMN_Stop(TIM_HandleTypeDef *h, uint32_t ch) { return tim_pwmn(h, ch, 0); }          /* the main output keeps running; HAL_TIM_PWM_Stop stops the timer */
HAL_StatusTypeDef HAL_TIMEx_OCN_Start(TIM_HandleTypeDef *h, uint32_t ch) { return tim_pwmn(h, ch, 1); }
HAL_StatusTypeDef HAL_TIMEx_OCN_Stop(TIM_HandleTypeDef *h, uint32_t ch) { return tim_pwmn(h, ch, 0); }

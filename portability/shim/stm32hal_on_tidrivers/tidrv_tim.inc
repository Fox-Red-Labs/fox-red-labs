/* TIM on a ClockP timer (time base, update interrupt) and the TI Drivers PWM (PWM outputs).
 * Time base: the period (Prescaler+1)*(Period+1) counts of the 96 MHz core clock, which is what HAL_RCC_GetPCLK1Freq reports, is rounded up to whole
 * ClockP system ticks (10 us on this SDK, so a 1 ms period is exact; a shorter one runs at one tick). The update flag (TIM_FLAG_UPDATE) is set each period
 * and cleared by __HAL_TIM_CLEAR_FLAG, so a polling loop works. Changing the period or the prescaler while the timer runs restarts it with the new period; HAL_TIM_PeriodElapsedCallback runs from the FreeRTOS timer task. The counter reads from the elapsed time.
 * PWM: every ST timer's channel 1 is TI Drivers PWM instance 0 (LGPT3 on DIO16, the red LED); the period is Prescaler/Period over the core clock,
 * the duty is Pulse/(Period+1). Input capture, output compare and encoder modes return HAL_ERROR (no equivalent built yet). */
typedef struct { ClockP_Struct clk; uint8_t made, running, it; volatile uint8_t upd; uint32_t ticks, t0, cnt0; uint32_t pulse[4]; uint8_t pol[4]; } fr_tim_t;
static fr_tim_t tims[18];
static PWM_Handle g_pwm; static uint8_t pwm_started; static TIM_HandleTypeDef *pwm_owner;
static const uint8_t ti_pwm_idx[] = { FR_TI_PWM_LIST };
static unsigned tim_n(TIM_HandleTypeDef *h) { return (unsigned)(h->Instance - fr_tim_inst) % 18u; }
__weak void HAL_TIM_Base_MspInit(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_PWM_MspInit(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_IC_MspInit(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_OC_DelayElapsedCallback(TIM_HandleTypeDef *h) { (void)h; }
__weak void HAL_TIM_PWM_PulseFinishedCallback(TIM_HandleTypeDef *h) { (void)h; }
void HAL_TIM_IRQHandler(TIM_HandleTypeDef *h) { (void)h; }
static uint32_t tim_period_ticks(TIM_HandleTypeDef *h) {
  uint64_t counts = ((uint64_t)h->Init.Prescaler + 1u) * ((uint64_t)h->Init.Period + 1u);
  uint64_t us = (counts * 1000000u + FR_CPUCLK_HZ - 1u) / FR_CPUCLK_HZ, tp = ClockP_getSystemTickPeriod();
  uint64_t t = (us + tp - 1u) / tp;
  return t ? (t > 0xFFFFFFFEu ? 0xFFFFFFFEu : (uint32_t)t) : 1u;
}
static void tim_cb(uintptr_t arg) {
  TIM_HandleTypeDef *h = (TIM_HandleTypeDef *)arg; fr_tim_t *t = &tims[tim_n(h)];
  t->upd = 1u;
  if (t->it) HAL_TIM_PeriodElapsedCallback(h);
}
HAL_StatusTypeDef HAL_TIM_Base_Init(TIM_HandleTypeDef *h) {
  fr_tim_t *t = &tims[tim_n(h)]; HAL_TIM_Base_MspInit(h);
  if (t->running) { ClockP_stop(ClockP_handle(&t->clk)); t->running = 0; }
  h->fr_period = h->Init.Period; t->ticks = tim_period_ticks(h); t->cnt0 = 0; t->upd = 0; h->State = 1; return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Base_DeInit(TIM_HandleTypeDef *h) { fr_tim_t *t = &tims[tim_n(h)]; if (t->running) { ClockP_stop(ClockP_handle(&t->clk)); t->running = 0; } h->State = 0; return HAL_OK; }
static HAL_StatusTypeDef tim_start(TIM_HandleTypeDef *h, int it) {
  fr_tim_t *t = &tims[tim_n(h)];
  t->ticks = tim_period_ticks(h); t->upd = 0;
  if (t->made) { ClockP_stop(ClockP_handle(&t->clk)); ClockP_destruct(&t->clk); t->made = 0; }
  uint32_t ticks = t->ticks;                                                                          /* ClockP counts system ticks */
  ClockP_Params p; ClockP_Params_init(&p); p.period = ticks; p.startFlag = true; p.arg = (uintptr_t)h;
  if (!ClockP_construct(&t->clk, tim_cb, ticks, &p)) return HAL_ERROR;
  t->made = 1; t->running = 1; t->it = (uint8_t)it; t->t0 = HAL_GetTick(); h->State = 2; return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *h) { return tim_start(h, 0); }
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *h) { return tim_start(h, 1); }
HAL_StatusTypeDef HAL_TIM_Base_Stop(TIM_HandleTypeDef *h) {
  fr_tim_t *t = &tims[tim_n(h)];
  if (t->running) { t->cnt0 = fr_tim_get_counter(h); ClockP_stop(ClockP_handle(&t->clk)); t->running = 0; } h->State = 1; return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef *h) { return HAL_TIM_Base_Stop(h); }
uint32_t fr_tim_get_counter(TIM_HandleTypeDef *h) {
  fr_tim_t *t = &tims[tim_n(h)];
  if (!t->running) return t->cnt0;
  uint64_t el = (uint64_t)(HAL_GetTick() - t->t0) * FR_CPUCLK_HZ / 1000u / ((uint64_t)h->Init.Prescaler + 1u);
  return (uint32_t)((el + t->cnt0) % ((uint64_t)h->Init.Period + 1u));
}
void fr_tim_set_counter(TIM_HandleTypeDef *h, uint32_t v) { fr_tim_t *t = &tims[tim_n(h)]; t->cnt0 = v; t->t0 = HAL_GetTick(); }
static void tim_resched(TIM_HandleTypeDef *h) { fr_tim_t *t = &tims[tim_n(h)]; if (t->running) tim_start(h, t->it); }     /* a running timer takes the new period at once */
void fr_tim_set_autoreload(TIM_HandleTypeDef *h, uint32_t v) { h->Init.Period = v; h->fr_period = v; tim_resched(h); }
void fr_tim_set_prescaler(TIM_HandleTypeDef *h, uint32_t v) { h->Init.Prescaler = v; tim_resched(h); }
void fr_tim_enable_it(TIM_HandleTypeDef *h, uint32_t it, int on) { if (it & TIM_IT_UPDATE) tims[tim_n(h)].it = (uint8_t)on; }
uint32_t fr_tim_get_flag(TIM_HandleTypeDef *h, uint32_t flag) { return (flag & TIM_FLAG_UPDATE) && tims[tim_n(h)].upd ? 1u : 0u; }
void fr_tim_clear_flag(TIM_HandleTypeDef *h, uint32_t flag) { if (flag & TIM_FLAG_UPDATE) tims[tim_n(h)].upd = 0u; }

HAL_StatusTypeDef HAL_TIM_PWM_Init(TIM_HandleTypeDef *h) { HAL_TIM_PWM_MspInit(h); h->fr_period = h->Init.Period; h->State = 1; return FR_N_PWM ? HAL_OK : HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_PWM_DeInit(TIM_HandleTypeDef *h) { (void)h; return HAL_OK; }
static unsigned tim_ch(uint32_t ch) { return ch >> 2; }
static uint32_t duty_frac(TIM_HandleTypeDef *h, unsigned c) {
  fr_tim_t *t = &tims[tim_n(h)]; uint64_t full = (uint64_t)h->Init.Period + 1u, pulse = t->pulse[c] > full ? full : t->pulse[c];
  if (t->pol[c]) pulse = full - pulse;
  return (uint32_t)(pulse * PWM_DUTY_FRACTION_MAX / full);
}
HAL_StatusTypeDef HAL_TIM_PWM_ConfigChannel(TIM_HandleTypeDef *h, TIM_OC_InitTypeDef *oc, uint32_t ch) {
  unsigned c = tim_ch(ch); if (c > 3u) return HAL_ERROR;
  fr_tim_t *t = &tims[tim_n(h)]; t->pulse[c] = oc->Pulse; t->pol[c] = oc->OCPolarity == TIM_OCPOLARITY_LOW; return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *h, uint32_t ch) {
  unsigned c = tim_ch(ch);
  if (c != 0u || !FR_N_PWM) return HAL_ERROR;
  if (g_pwm) { PWM_close(g_pwm); g_pwm = NULL; }
  PWM_init(); PWM_Params p; PWM_Params_init(&p);
  p.idleLevel = PWM_IDLE_LOW; p.periodUnits = PWM_PERIOD_US;
  uint64_t us = ((uint64_t)h->Init.Prescaler + 1u) * ((uint64_t)h->Init.Period + 1u) * 1000000u / FR_CPUCLK_HZ;
  p.periodValue = us ? (uint32_t)us : 1u; p.dutyUnits = PWM_DUTY_FRACTION; p.dutyValue = duty_frac(h, c);
  g_pwm = PWM_open(ti_pwm_idx[0], &p); if (!g_pwm) return HAL_ERROR;
  PWM_start(g_pwm); pwm_started = 1; pwm_owner = h; h->State = 2; return HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_PWM_Start_IT(TIM_HandleTypeDef *h, uint32_t ch) { return HAL_TIM_PWM_Start(h, ch); }
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; if (g_pwm) { PWM_stop(g_pwm); PWM_close(g_pwm); g_pwm = NULL; } pwm_started = 0; return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_PWM_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch) { return HAL_TIM_PWM_Stop(h, ch); }
void fr_tim_set_compare(TIM_HandleTypeDef *h, uint32_t ch, uint32_t pulse) {
  unsigned c = tim_ch(ch); if (c > 3u) return;
  tims[tim_n(h)].pulse[c] = pulse;
  if (pwm_started && g_pwm && c == 0u) PWM_setDuty(g_pwm, duty_frac(h, c));
}
uint32_t fr_tim_get_compare(TIM_HandleTypeDef *h, uint32_t ch) { unsigned c = tim_ch(ch); return c > 3u ? 0u : tims[tim_n(h)].pulse[c]; }
HAL_StatusTypeDef HAL_TIM_IC_Init(TIM_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_IC_ConfigChannel(TIM_HandleTypeDef *h, TIM_IC_InitTypeDef *ic, uint32_t ch) { (void)h; (void)ic; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_IC_Start(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_IC_Stop(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_OK; }
HAL_StatusTypeDef HAL_TIM_IC_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_OK; }
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return 0u; }
HAL_StatusTypeDef HAL_TIM_OC_Init(TIM_HandleTypeDef *h) { (void)h; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_OC_ConfigChannel(TIM_HandleTypeDef *h, TIM_OC_InitTypeDef *oc, uint32_t ch) { (void)h; (void)oc; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_OC_Start_IT(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_ERROR; }
HAL_StatusTypeDef HAL_TIM_OC_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch) { (void)h; (void)ch; return HAL_OK; }
/* The LGPT3 timer behind PWM instance 0: its target (period - 1) and channel 0 compare, in 48 MHz counts, for the read-back proof. */
#include DeviceFamily_constructPath(inc/hw_lgpt.h)
#include DeviceFamily_constructPath(inc/hw_types.h)
void fr_pwm_regs(uint32_t *tgt, uint32_t *cc) { *tgt = HWREG(LGPT3_BASE + LGPT_O_TGT); *cc = HWREG(LGPT3_BASE + LGPT_O_C0CC); }

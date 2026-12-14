/* Check: a timer-triggered ADC, ST's HAL_TIMEx_MasterConfigSynchronization (TRGO selection) with ExternalTrigConv naming the timer.
   No wire and no host bytes: the ADC reads its internal temperature channel (the value does not matter, only how many conversions finish).
   The timer is TIM2; its own update interrupt is counted as the reference, and SysTick (HAL_GetTick) gives the seconds.
   T1 software start still converts once per start, T2 TRGO UPDATE at 500 Hz (conversions equal the timer's updates within 1, the rate within 3 percent,
   none while the timer is stopped), T3 OC2REF on a 250 Hz PWM timer with ADC edge FALLING and again with RISING (each gives the timer rate within 1),
   T4 TRGO RESET and an EXTI trigger name are refused (HAL_ERROR), T5 call order timer-first and ADC-first both convert.
   Each line is "TRGO Cn <name> PASS|FAIL <numbers>"; "TRGO DONE pass=<n> fail=<n>" ends a round. Expectation: port/EXPECTATION-trgo-deadtime-2026-12-11.txt
   Build: BOARD=mspm0g3519|mspm0g5187|mspm0l2228 build.sh tim_trgo_check boards/<board>/selftest.syscfg test/tim_trgo_check.c -DUSE_HAL_DRIVER */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static ADC_HandleTypeDef hadc;
static TIM_HandleTypeDef htim;
static volatile uint32_t conv_n, upd_n;
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h) { (void)h; conv_n++; }
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; upd_n++; }
static int npass, nfail;
static void say(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void rep(int n, const char *name, int ok, unsigned a, unsigned b) {
  char l[96]; snprintf(l, sizeof l, "TRGO C%d %s %s %u %u\r\n", n, name, ok ? "PASS" : "FAIL", a, b); say(l); if (ok) npass++; else nfail++;
}
static unsigned diff(unsigned a, unsigned b) { return a > b ? a - b : b - a; }
/* the ADC: temperature channel, the trigger and edge given, one conversion per trigger */
static HAL_StatusTypeDef adc_setup(uint32_t trig, uint32_t edge) {
  ADC_ChannelConfTypeDef cc = { .Channel = ADC_CHANNEL_TEMPSENSOR, .Rank = ADC_REGULAR_RANK_1 };
  HAL_ADC_DeInit(&hadc);
  hadc = (ADC_HandleTypeDef){ .Instance = ADC1 };
  hadc.Init.ExternalTrigConv = trig; hadc.Init.ExternalTrigConvEdge = edge;
  if (HAL_ADC_Init(&hadc) != HAL_OK) return HAL_ERROR;
  return HAL_ADC_ConfigChannel(&hadc, &cc);
}
static void trgo(uint32_t sel) {
  TIM_MasterConfigTypeDef m = { .MasterOutputTrigger = sel, .MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE };
  HAL_TIMEx_MasterConfigSynchronization(&htim, &m);
}
static void timer_base(unsigned hz) {
  HAL_TIM_Base_DeInit(&htim);
  htim = (TIM_HandleTypeDef){ .Instance = TIM2 };
  htim.Init.Prescaler = SystemCoreClock / 100000u - 1u; htim.Init.Period = 100000u / hz - 1u;
  HAL_TIM_Base_Init(&htim);
}
/* one timed window: both counts and the milliseconds it took */
static void window(uint32_t ms, uint32_t *conv, uint32_t *upd, uint32_t *took) {
  uint32_t t0, c0 = conv_n, u0 = upd_n; t0 = HAL_GetTick();
  while (HAL_GetTick() - t0 < ms) { }
  *took = HAL_GetTick() - t0; *conv = conv_n - c0; *upd = upd_n - u0;
}
/* TRGO UPDATE at hz, ADC on TIM2's TRGO; order 0 timer first, 1 ADC first; returns conversions, updates, ms */
static int run_update(unsigned hz, int order, uint32_t *conv, uint32_t *upd, uint32_t *ms) {
  int ok = 1;
  if (order == 0) { timer_base(hz); trgo(TIM_TRGO_UPDATE); ok &= adc_setup(ADC_EXTERNALTRIG_T2_TRGO, ADC_EXTERNALTRIGCONVEDGE_RISING) == HAL_OK; }
  else { ok &= adc_setup(ADC_EXTERNALTRIG_T2_TRGO, ADC_EXTERNALTRIGCONVEDGE_RISING) == HAL_OK; timer_base(hz); trgo(TIM_TRGO_UPDATE); }
  ok &= HAL_ADC_Start_IT(&hadc) == HAL_OK;
  ok &= HAL_TIM_Base_Start_IT(&htim) == HAL_OK;
  window(order ? 400 : 1000, conv, upd, ms);
  HAL_TIM_Base_Stop_IT(&htim); HAL_ADC_Stop_IT(&hadc);
  return ok;
}
/* OC2REF on a PWM timer at hz with the ADC edge given; returns conversions and updates over 1 s */
static int run_oc2(unsigned hz, uint32_t edge, uint32_t *conv, uint32_t *upd, uint32_t *ms) {
  TIM_OC_InitTypeDef oc = { .OCMode = TIM_OCMODE_PWM1, .OCPolarity = TIM_OCPOLARITY_HIGH };
  int ok = 1;
  timer_base(hz); trgo(TIM_TRGO_OC2REF);
  oc.Pulse = htim.Init.Period / 2u;
  ok &= HAL_TIM_PWM_ConfigChannel(&htim, &oc, TIM_CHANNEL_2) == HAL_OK;
  ok &= adc_setup(ADC_EXTERNALTRIG_T2_CC2, edge) == HAL_OK;
  ok &= HAL_ADC_Start_IT(&hadc) == HAL_OK;
  ok &= HAL_TIM_PWM_Start(&htim, TIM_CHANNEL_2) == HAL_OK;
  ok &= HAL_TIM_Base_Start_IT(&htim) == HAL_OK;
  window(1000, conv, upd, ms);
  HAL_TIM_Base_Stop_IT(&htim); HAL_TIM_PWM_Stop(&htim, TIM_CHANNEL_2); HAL_ADC_Stop_IT(&hadc);
  return ok;
}
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  for (;;) {
    uint32_t c, u, ms; int ok; unsigned v;
    npass = nfail = 0; HAL_Delay(20);
    /* T1 software start */
    ok = adc_setup(ADC_SOFTWARE_START, ADC_EXTERNALTRIGCONVEDGE_NONE) == HAL_OK && HAL_ADC_Start(&hadc) == HAL_OK && HAL_ADC_PollForConversion(&hadc, 50) == HAL_OK;
    v = ok ? HAL_ADC_GetValue(&hadc) : 0; HAL_ADC_Stop(&hadc);
    rep(1, "software_start", ok && v >= 1 && v <= 4095, v, 0);
    /* T2 UPDATE at 500 Hz, then the timer stopped */
    conv_n = 0; ok = run_update(500, 0, &c, &u, &ms);
    rep(2, "update_500hz", ok && diff(c, u) <= 1 && u > 0 && diff(u * 1000u / (ms ? ms : 1u), 500u) <= 15u, c, u);
    { uint32_t c2, u2, t2; window(100, &c2, &u2, &t2); rep(2, "stopped_no_conv", c2 == 0, c2, u2); }
    /* T3 OC2REF, falling (compare match) and rising (update), 250 Hz */
    ok = run_oc2(250, ADC_EXTERNALTRIGCONVEDGE_FALLING, &c, &u, &ms);
    rep(3, "oc2ref_falling", ok && diff(c, u) <= 1 && u > 0, c, u);
    ok = run_oc2(250, ADC_EXTERNALTRIGCONVEDGE_RISING, &c, &u, &ms);
    rep(3, "oc2ref_rising", ok && diff(c, u) <= 1 && u > 0, c, u);
    /* T4 the two refusals */
    timer_base(500); trgo(TIM_TRGO_RESET);
    ok = adc_setup(ADC_EXTERNALTRIG_T2_TRGO, ADC_EXTERNALTRIGCONVEDGE_RISING) == HAL_OK;
    conv_n = 0; { HAL_StatusTypeDef s = HAL_ADC_Start_IT(&hadc); HAL_TIM_Base_Start_IT(&htim); HAL_Delay(100); HAL_TIM_Base_Stop_IT(&htim);
      rep(4, "reset_refused", ok && s == HAL_ERROR && conv_n == 0, (unsigned)s, conv_n); }
    HAL_ADC_Stop_IT(&hadc);
    rep(4, "exti_trigger_refused", adc_setup(ADC_EXTERNALTRIG_EXT_IT11, ADC_EXTERNALTRIGCONVEDGE_RISING) == HAL_ERROR, 0, 0);
    /* T5 call order: ADC first (the timer-first order ran in T2) */
    ok = run_update(500, 1, &c, &u, &ms);
    rep(5, "adc_first_order", ok && c > 0 && diff(c, u) <= 1, c, u);
    { char l[64]; snprintf(l, sizeof l, "TRGO DONE pass=%d fail=%d\r\n", npass, nfail); say(l); }
    HAL_Delay(2000);
  }
}

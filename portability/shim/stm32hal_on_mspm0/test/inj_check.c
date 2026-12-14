/* Check: injected ADC conversions (HAL_ADCEx_Injected*), stm32_hal_inj.inc. No wire and no host bytes: every rank reads the internal temperature channel (the value does not matter, only
   which memory it lands in and how many conversions finish). The trigger timer is TIM2; its own update interrupt is counted as the reference, and SysTick (HAL_GetTick) gives the seconds.
   J1 one injected rank configures, J2 a software start converts into the injected memory and leaves the regular memory 0 as it was, J3 two ranks land in two memories (the top two),
   J4 Start_IT gives one callback per start, J5 TIM2 TRGO UPDATE at 200 Hz starts the group (callbacks equal the timer's updates within 1), J6 HAL_ADC_Start is refused while the timer
   start runs, J7 AutoInjectedConv and J8 five ranks or an offset return HAL_ERROR, J9 after the group stops the regular start converts again.
   On the LP-MSPM0G5187 the config call returns HAL_ERROR (one line, J0).
   Each line is "INJ Jn <name> PASS|FAIL <numbers>"; "INJ DONE pass=<n> fail=<n>" ends a round. Expectation: port/EXPECTATION-encoder-injected-2026-12-11.txt
   Build: BOARD=mspm0g3519|mspm0g5187|mspm0l2228 build.sh inj_check boards/<board>/selftest.syscfg test/inj_check.c -DUSE_HAL_DRIVER */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static ADC_HandleTypeDef hadc;
static TIM_HandleTypeDef htim;
static volatile uint32_t inj_n, upd_n;
void HAL_ADCEx_InjectedConvCpltCallback(ADC_HandleTypeDef *h) { (void)h; inj_n++; }
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; upd_n++; }
static int npass, nfail;
static void say(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void rep(int n, const char *name, int ok, unsigned a, unsigned b) {
  char l[96]; snprintf(l, sizeof l, "INJ J%d %s %s %u %u\r\n", n, name, ok ? "PASS" : "FAIL", a, b); say(l); if (ok) npass++; else nfail++;
}
static unsigned diff(unsigned a, unsigned b) { return a > b ? a - b : b - a; }
static HAL_StatusTypeDef reg_setup(void) {
  ADC_ChannelConfTypeDef cc = { .Channel = ADC_CHANNEL_TEMPSENSOR, .Rank = ADC_REGULAR_RANK_1 };
  HAL_ADC_DeInit(&hadc);
  hadc = (ADC_HandleTypeDef){ .Instance = ADC1 };
  hadc.Init.ExternalTrigConv = ADC_SOFTWARE_START; hadc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  if (HAL_ADC_Init(&hadc) != HAL_OK) return HAL_ERROR;
  return HAL_ADC_ConfigChannel(&hadc, &cc);
}
static ADC_InjectionConfTypeDef icfg(uint32_t rank, uint32_t n, uint32_t trig, uint32_t edge) {
  ADC_InjectionConfTypeDef c = { 0 };
  c.InjectedChannel = ADC_CHANNEL_TEMPSENSOR; c.InjectedRank = rank; c.InjectedNbrOfConversion = n; c.InjectedSamplingTime = ADC_SAMPLETIME_DEFAULT;
  c.InjectedSingleDiff = ADC_SINGLE_ENDED; c.ExternalTrigInjecConv = trig; c.ExternalTrigInjecConvEdge = edge;
  c.AutoInjectedConv = DISABLE; c.InjectedDiscontinuousConvMode = DISABLE; c.InjectedOffset = 0;
  return c;
}
static void timer_base(unsigned hz) {
  HAL_TIM_Base_DeInit(&htim);
  htim = (TIM_HandleTypeDef){ .Instance = TIM2 };
  htim.Init.Prescaler = SystemCoreClock / 100000u - 1u; htim.Init.Period = 100000u / hz - 1u;
  HAL_TIM_Base_Init(&htim);
}
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  for (;;) {
    npass = nfail = 0; HAL_Delay(20);
#ifdef __MSPM0G5187__
    { int ok = reg_setup() == HAL_OK; ADC_InjectionConfTypeDef c = icfg(ADC_INJECTED_RANK_1, 1, ADC_INJECTED_SOFTWARE_START, ADC_EXTERNALTRIGINJECCONV_EDGE_NONE);
      rep(0, "g5187_refused", ok && HAL_ADCEx_InjectedConfigChannel(&hadc, &c) == HAL_ERROR && HAL_ADCEx_InjectedStart(&hadc) == HAL_ERROR, 0, 0); }
#else
    {
      ADC_InjectionConfTypeDef c; uint32_t r0, v, v1, v2; int ok;
      /* J1 one rank; J2 software start */
      ok = reg_setup() == HAL_OK && HAL_ADC_Start(&hadc) == HAL_OK && HAL_ADC_PollForConversion(&hadc, 50) == HAL_OK;
      r0 = ok ? HAL_ADC_GetValue(&hadc) : 0; HAL_ADC_Stop(&hadc);
      c = icfg(ADC_INJECTED_RANK_1, 1, ADC_INJECTED_SOFTWARE_START, ADC_EXTERNALTRIGINJECCONV_EDGE_NONE);
      rep(1, "config_one_rank", ok && HAL_ADCEx_InjectedConfigChannel(&hadc, &c) == HAL_OK, r0, 0);
      ok = HAL_ADCEx_InjectedStart(&hadc) == HAL_OK && HAL_ADCEx_InjectedPollForConversion(&hadc, 50) == HAL_OK;
      v = ok ? HAL_ADCEx_InjectedGetValue(&hadc, ADC_INJECTED_RANK_1) : 0;
      rep(2, "software_start", ok && v >= 1 && v <= 4095 && DL_ADC12_getMemResult(ADC0, DL_ADC12_MEM_IDX_0) == r0, v, r0);
      HAL_ADCEx_InjectedStop(&hadc);
      /* J3 two ranks land in memories 10 and 11 */
      c = icfg(ADC_INJECTED_RANK_1, 2, ADC_INJECTED_SOFTWARE_START, ADC_EXTERNALTRIGINJECCONV_EDGE_NONE);
      ok = HAL_ADCEx_InjectedConfigChannel(&hadc, &c) == HAL_OK;
      c = icfg(ADC_INJECTED_RANK_2, 2, ADC_INJECTED_SOFTWARE_START, ADC_EXTERNALTRIGINJECCONV_EDGE_NONE);
      ok &= HAL_ADCEx_InjectedConfigChannel(&hadc, &c) == HAL_OK;
      ok &= HAL_ADCEx_InjectedStart(&hadc) == HAL_OK && HAL_ADCEx_InjectedPollForConversion(&hadc, 50) == HAL_OK;
      v1 = HAL_ADCEx_InjectedGetValue(&hadc, ADC_INJECTED_RANK_1); v2 = HAL_ADCEx_InjectedGetValue(&hadc, ADC_INJECTED_RANK_2);
      rep(3, "two_ranks_two_memories", ok && v1 >= 1 && v2 >= 1 && v1 == DL_ADC12_getMemResult(ADC0, DL_ADC12_MEM_IDX_10) && v2 == DL_ADC12_getMemResult(ADC0, DL_ADC12_MEM_IDX_11), v1, v2);
      HAL_ADCEx_InjectedStop(&hadc);
      /* J4 interrupt start: one callback per start */
      inj_n = 0; ok = 1;
      for (int k = 0; k < 5; k++) { ok &= HAL_ADCEx_InjectedStart_IT(&hadc) == HAL_OK; HAL_Delay(20); }
      HAL_ADCEx_InjectedStop_IT(&hadc);
      rep(4, "start_it_count", ok && inj_n == 5, inj_n, 5);
      /* J5 timer start, J6 regular start refused while it runs */
      c = icfg(ADC_INJECTED_RANK_1, 1, ADC_EXTERNALTRIGINJEC_T2_TRGO, ADC_EXTERNALTRIGINJECCONV_EDGE_RISING);
      ok = HAL_ADCEx_InjectedConfigChannel(&hadc, &c) == HAL_OK;
      timer_base(200);
      { TIM_MasterConfigTypeDef m = { .MasterOutputTrigger = TIM_TRGO_UPDATE, .MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE }; HAL_TIMEx_MasterConfigSynchronization(&htim, &m); }
      inj_n = 0; upd_n = 0;
      ok &= HAL_ADCEx_InjectedStart_IT(&hadc) == HAL_OK;
      ok &= HAL_TIM_Base_Start_IT(&htim) == HAL_OK;
      { uint32_t t0 = HAL_GetTick(); while (HAL_GetTick() - t0 < 1000) { } }
      { HAL_StatusTypeDef rs = HAL_ADC_Start(&hadc);
        HAL_TIM_Base_Stop_IT(&htim);
        { uint32_t i = inj_n, u = upd_n; rep(5, "timer_start_200hz", ok && u > 0 && diff(i, u) <= 1, i, u); }
        rep(6, "regular_refused_while_timer_runs", rs == HAL_ERROR, (unsigned)rs, 0); }
      HAL_ADCEx_InjectedStop_IT(&hadc);
      /* J7 AutoInjectedConv, J8 five ranks and an offset */
      c = icfg(ADC_INJECTED_RANK_1, 1, ADC_INJECTED_SOFTWARE_START, ADC_EXTERNALTRIGINJECCONV_EDGE_NONE); c.AutoInjectedConv = ENABLE;
      rep(7, "auto_injected_refused", HAL_ADCEx_InjectedConfigChannel(&hadc, &c) == HAL_ERROR, 0, 0);
      c = icfg(ADC_INJECTED_RANK_1, 5, ADC_INJECTED_SOFTWARE_START, ADC_EXTERNALTRIGINJECCONV_EDGE_NONE);
      { int a = HAL_ADCEx_InjectedConfigChannel(&hadc, &c) == HAL_ERROR;
        c = icfg(ADC_INJECTED_RANK_1, 1, ADC_INJECTED_SOFTWARE_START, ADC_EXTERNALTRIGINJECCONV_EDGE_NONE); c.InjectedOffset = 100;
        rep(8, "five_ranks_and_offset_refused", a && HAL_ADCEx_InjectedConfigChannel(&hadc, &c) == HAL_ERROR, a, 0); }
      /* J9 the regular start converts again */
      ok = HAL_ADC_Start(&hadc) == HAL_OK && HAL_ADC_PollForConversion(&hadc, 50) == HAL_OK; v = ok ? HAL_ADC_GetValue(&hadc) : 0; HAL_ADC_Stop(&hadc);
      rep(9, "regular_after_group", ok && v >= 1 && v <= 4095, v, 0);
    }
#endif
    { char l[64]; snprintf(l, sizeof l, "INJ DONE pass=%d fail=%d\r\n", npass, nfail); say(l); }
    HAL_Delay(2000);
  }
}

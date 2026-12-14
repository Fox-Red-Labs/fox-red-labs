/* Meter-style proof on the LP-MSPM0L1306 (also builds for the C1104): ST's LPTIM pulse counter, fed with no wire, sleeping between periodic wakes.
   The generator is a timer whose period event goes out on the event fabric (layer: -DFR_LPTIM_FABRIC, rate FR_LPTIM_GEN_HZ); the counter is HAL_LPTIM_Counter_Start_IT.
   The CPU sleeps (HAL_PWR_EnterSTOPMode, wake from the HAL timer TIM2 every 500 ms) and each wake prints the pulse total. 3 s before anything sleeps, so the debugger can get in.
   Mode A (default): sleeping run, expected total after wake k = k * 500 ms * rate (50 per wake at 100 per second), within one pulse of timer phase.
   Mode B (-DFR_LPTIM_GEN_COUNT): the generator's own interrupt counts the pulses it makes (the CPU wakes at the pulse rate); the hardware total must equal that count. */
#include <stdio.h>
#include "ti_msp_dl_config.h"
#ifdef FR_LPTIM_GEN_COUNT
extern volatile uint32_t fr_lptim_gen_n;
#endif
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static LPTIM_HandleTypeDef hlptim;
static TIM_HandleTypeDef htim;
static volatile uint32_t wraps_cb, wake_n;
void HAL_LPTIM_AutoReloadMatchCallback(LPTIM_HandleTypeDef *h) { (void)h; wraps_cb++; }
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; wake_n++; }
#define PERIOD 300u                  /* the counter's ARR, as ST: it counts 0 to ARR, so a wrap every 301 pulses (and every wake wraps it a few times) */
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  printf("METER start rate=%u period=%u\r\n", (unsigned)FR_LPTIM_GEN_HZ, (unsigned)PERIOD);
  HAL_Delay(3000);                   /* nothing sleeps for 3 s */
  hlptim.Instance = LPTIM1;
  hlptim.Init.Clock.Source = LPTIM_CLOCKSOURCE_APBCLOCK_LPOSC; hlptim.Init.Clock.Prescaler = LPTIM_PRESCALER_DIV1;
  hlptim.Init.UltraLowPowerClock.Polarity = LPTIM_CLOCKPOLARITY_RISING; hlptim.Init.UltraLowPowerClock.SampleTime = LPTIM_CLOCKSAMPLETIME_DIRECTTRANSITION;
  hlptim.Init.Trigger.Source = LPTIM_TRIGSOURCE_SOFTWARE; hlptim.Init.OutputPolarity = LPTIM_OUTPUTPOLARITY_HIGH; hlptim.Init.UpdateMode = LPTIM_UPDATE_IMMEDIATE;
  hlptim.Init.CounterSource = LPTIM_COUNTERSOURCE_EXTERNAL; hlptim.Init.Input1Source = LPTIM_INPUT1SOURCE_GPIO; hlptim.Init.Input2Source = LPTIM_INPUT2SOURCE_GPIO;
  if (HAL_LPTIM_Init(&hlptim) != HAL_OK) { printf("METER FAIL init\r\n"); for (;;) { } }
  htim.Instance = TIM2; htim.Init.Prescaler = SystemCoreClock / 10000u - 1u; htim.Init.Period = 4999;   /* 500 ms */
  HAL_TIM_Base_Init(&htim);
  wake_n = 0; wraps_cb = 0;
  HAL_TIM_Base_Start_IT(&htim);
  if (HAL_LPTIM_Counter_Start_IT(&hlptim, PERIOD) != HAL_OK) { printf("METER FAIL start\r\n"); for (;;) { } }
  uint32_t seen = 0;
  for (;;) {
    while (wake_n == seen) {
#ifdef FR_LPTIM_GEN_COUNT
      __WFI();                       /* sleeping, but the generator's interrupt wakes it at the pulse rate */
#else
      HAL_PWR_EnterSTOPMode(PWR_LOWPOWERREGULATOR_ON, PWR_STOPENTRY_WFI);
#endif
    }
    seen = wake_n;
    __disable_irq();                 /* a wrap whose interrupt has not run yet is counted from the pending flag */
    uint32_t w = hlptim.fr_wraps + (DL_Timer_getRawInterruptStatus(LPTIM1, DL_TIMER_INTERRUPT_LOAD_EVENT) ? 1u : 0u);
    uint32_t total = w * (PERIOD + 1u) + HAL_LPTIM_ReadCounter(&hlptim);
    __enable_irq();
#ifdef FR_LPTIM_GEN_COUNT
    printf("METER wake=%u total=%u gen=%u\r\n", (unsigned)seen, (unsigned)total, (unsigned)fr_lptim_gen_n);
#else
    printf("METER wake=%u total=%u expect=%u\r\n", (unsigned)seen, (unsigned)total, (unsigned)(seen * 500u * FR_LPTIM_GEN_HZ / 1000u));
#endif
    if (seen >= 20) { printf("METER DONE\r\n"); for (;;) { __WFI(); } }
  }
}

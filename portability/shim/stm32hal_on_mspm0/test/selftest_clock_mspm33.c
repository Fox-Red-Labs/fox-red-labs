/* Clock self-test for the STM32 HAL layer on the LP-MSPM33C321A (ported from selftest_clock.c: the reference timer is TIMG4_0 on LFCLK (only TIMG4_0 and TIMG4_1 can take LFCLK: logs/mspm33c321a/lfclk-timer-probe.log), the rows go to the RAM buffer fr_log too).
 * Original header: Clock self-test for the STM32 HAL layer on an LP-MSPM0 board: ST's RCC calls move the real clock, and everything that depends on the
 * clock follows. Needs no wires (UART and SPI use the chip's internal loopback). One line per row: "C<n> <row> PASS|FAIL <detail>".
 * References: the frequency clock counter (MCLK against LFCLK) and a timer clocked from LFCLK (32.768 kHz, 30.5 us per count).
 * Build: BOARD=mspm0g3507 build.sh selftest_clock test/selftest.syscfg test/selftest_clock.c -DUSE_HAL_DRIVER [-DFR_SPI_INTERNAL_LOOPBACK]
 * BUILDS ONLY until a board agent runs it: expectations are in EXPECTATION-clock-2026-12-08.txt. */
#include <stdio.h>
#include "ti_msp_dl_config.h"

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
char fr_log[8192]; volatile uint32_t fr_log_n; volatile uint32_t fr_done;
static void out(const char *s) {
  uint32_t n = (uint32_t)strlen(s);
  for (uint32_t i = 0; i < n && fr_log_n < sizeof fr_log - 1; i++) fr_log[fr_log_n++] = s[i];
  HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)n, 1000);
}
static char line[200];
#define REPORT(n, row, ok, ...) do { int ok_ = (int)(ok), l = snprintf(line, sizeof line, "C%d %s %s ", n, row, ok_ == 2 ? "SKIP" : ok_ ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)
#define NEAR(v, ref, pct) ((uint64_t)(v) * 100u >= (uint64_t)(ref) * (100u - (pct)) && (uint64_t)(v) * 100u <= (uint64_t)(ref) * (100u + (pct)))

/* the 64 MHz ST program asks for, and what this chip can give it: the layer's own plan for the request */
#define EXP_64 fr_clk_plan_hz(64000000u)

/* reference timer: TIMG4_0 from LFCLK, 16 bit, counts down; one count is 30.5 us, the span is 2 s */
static void ref_start(void) {
  DL_Timer_reset(TIMG4_0); DL_Timer_enablePower(TIMG4_0); delay_cycles(64);
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_LFCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0 };
  DL_Timer_setClockConfig(TIMG4_0, &cc);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = 0xFFFF, .startTimer = DL_TIMER_START };
  DL_Timer_initTimerMode(TIMG4_0, &tc); DL_Timer_enableClock(TIMG4_0);
}
static uint32_t ref_now(void) { return (0xFFFFu - DL_Timer_getTimerCount(TIMG4_0)) & 0xFFFFu; }
static uint32_t ref_us(uint32_t a, uint32_t b) { return (uint32_t)((((b - a) & 0xFFFFu) * 1000000ull) / 32768u); }

static uint32_t delay_us(uint32_t ms) { uint32_t a = ref_now(); HAL_Delay(ms); return ref_us(a, ref_now()); }
/* a blocking transmit of n bytes through the UART's internal loopback, timed: the wire time at the baud rate the layer set */
static uint32_t baud_probe(uint32_t baud, uint32_t n, uint32_t *measured_baud) {
  UART_HandleTypeDef h = huart; h.Init.BaudRate = baud;
  static uint8_t buf[200]; memset(buf, 0x55, sizeof buf);
  HAL_UART_Init(&h); DL_UART_Main_enableLoopbackMode(FR_DLUART(FR_UART0));
  uint32_t a = ref_now(); HAL_UART_Transmit(&h, buf, (uint16_t)n, 5000); uint32_t us = ref_us(a, ref_now());
  while (!DL_UART_Main_isRXFIFOEmpty(FR_DLUART(FR_UART0))) (void)DL_UART_Main_receiveData(FR_DLUART(FR_UART0));
  DL_UART_Main_disableLoopbackMode(FR_DLUART(FR_UART0));
  HAL_UART_Init(&huart);                                                  /* the console again, at 115200 */
  *measured_baud = us ? (uint32_t)((uint64_t)n * 10u * 1000000u / us) : 0u;
  return us;
}
/* the MSPM33 SDK has no frequency counter (FR_HW_NO_FCC): the CPU clock is measured with the core'"'"'s own cycle counter (DWT) over 1638 LFCLK counts (50 ms) */
static uint32_t fcc(void) {
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  uint32_t a = ref_now(); while (ref_now() == a) { } a = ref_now();
  uint32_t c0 = DWT->CYCCNT; while (((ref_now() - a) & 0xFFFFu) < 1638u) { } uint32_t c1 = DWT->CYCCNT, b = ref_now();
  uint32_t n = (b - a) & 0xFFFFu; return n ? (uint32_t)(((uint64_t)(c1 - c0) * 32768u) / n) : 0u;
}

static volatile uint32_t tim_n, tim_t[8];
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; if (tim_n < 8) tim_t[tim_n] = ref_now(); tim_n++; }

static void st_config(uint32_t pllN, uint32_t pllR, uint32_t src_pll, uint32_t ahb) {      /* ST's NUCLEO-G071RB SystemClock_Config shape: HSI 16 MHz, PLL M1 * N / R */
  RCC_OscInitTypeDef o = {0}; RCC_ClkInitTypeDef c = {0};
  o.OscillatorType = RCC_OSCILLATORTYPE_HSI; o.HSIState = RCC_HSI_ON; o.HSIDiv = RCC_HSI_DIV1; o.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  o.PLL.PLLState = src_pll ? RCC_PLL_ON : RCC_PLL_OFF; o.PLL.PLLSource = RCC_PLLSOURCE_HSI; o.PLL.PLLM = RCC_PLLM_DIV1; o.PLL.PLLN = pllN; o.PLL.PLLR = pllR; o.PLL.PLLP = RCC_PLLP_DIV2;
  HAL_RCC_OscConfig(&o);
  c.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1;
  c.SYSCLKSource = src_pll ? RCC_SYSCLKSOURCE_PLLCLK : RCC_SYSCLKSOURCE_HSI; c.AHBCLKDivider = ahb; c.APB1CLKDivider = RCC_HCLK_DIV1;
  HAL_RCC_ClockConfig(&c, 2u);
}

int main(void) {
  SYSCFG_DL_init();
  HAL_Init();
  uint32_t cause = (uint32_t)DL_SYSCTL_getResetCause();
  HAL_UART_Init(&huart);
  ref_start();
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-clock reset_cause=0x%x mclk=%u ulp=%u\r\n", (unsigned)cause, (unsigned)fr_clk.mclk, (unsigned)fr_clk.ulp); out(line);
  uint32_t m, us, bd, boot_hz = fr_clk.mclk;

  /* C1 to C4: the clock SysConfig set, before any ST clock call */
  REPORT(1, "boot.reads", SystemCoreClock == boot_hz && HAL_RCC_GetHCLKFreq() == boot_hz && HAL_RCC_GetSysClockFreq() == boot_hz, "SystemCoreClock %u HCLK %u SYSCLK %u, chip %u", (unsigned)SystemCoreClock, (unsigned)HAL_RCC_GetHCLKFreq(), (unsigned)HAL_RCC_GetSysClockFreq(), (unsigned)boot_hz);
  m = fcc(); REPORT(2, "boot.mclk_measured", NEAR(m, boot_hz, 1), "frequency counter %u Hz against %u", (unsigned)m, (unsigned)boot_hz);
  us = delay_us(100); REPORT(3, "boot.delay100", NEAR(us, 100000u, 3), "HAL_Delay(100) took %u us on the LFCLK timer", (unsigned)us);
  us = baud_probe(9600, 100, &bd); REPORT(4, "boot.baud9600", NEAR(bd, 9600u, 3), "100 bytes in %u us = %u baud", (unsigned)us, (unsigned)bd);

  /* C5 to C9: ST asks for 64 MHz (HSI 16 * 8 / 2); the chip gives EXP_64 and the program is told 64 MHz */
  st_config(8, RCC_PLLR_DIV2, 1, RCC_SYSCLK_DIV1);
  REPORT(5, "cfg64.reads", HAL_RCC_GetHCLKFreq() == 64000000u && SystemCoreClock == 64000000u && fr_clk.mclk == EXP_64, "HCLK %u SystemCoreClock %u real MCLK %u (expect 64000000, 64000000, %u)", (unsigned)HAL_RCC_GetHCLKFreq(), (unsigned)SystemCoreClock, (unsigned)fr_clk.mclk, (unsigned)EXP_64);
  m = fcc(); REPORT(6, "cfg64.mclk_measured", NEAR(m, EXP_64, 1), "frequency counter %u Hz against %u", (unsigned)m, (unsigned)EXP_64);
  us = delay_us(100); REPORT(7, "cfg64.delay100", NEAR(us, 100000u, 3), "HAL_Delay(100) took %u us", (unsigned)us);
  us = baud_probe(9600, 100, &bd); REPORT(8, "cfg64.baud9600", NEAR(bd, 9600u, 3), "100 bytes in %u us = %u baud (ULPCLK %u)", (unsigned)us, (unsigned)bd, (unsigned)fr_clk.ulp);
  {   /* a timer the way CubeMX writes it for 64 MHz: prescaler 6399 (10 kHz), period 999 (100 ms), on four different chip timers (32-bit TIMG12_0, TIMG4_1, TIMG8_0, TIMA0_0; TIMG4_0 is the reference timer) */
    static TIM_HandleTypeDef ht[4] = { { .Instance = TIM2, .Init = { 6399, 0, 999, 0, 0, 0 } }, { .Instance = TIM4, .Init = { 6399, 0, 999, 0, 0, 0 } }, { .Instance = TIM6, .Init = { 6399, 0, 999, 0, 0, 0 } }, { .Instance = TIM1, .Init = { 6399, 0, 999, 0, 0, 0 } } };
    static const char *tn[4] = { "TIM2", "TIM4", "TIM6", "TIM1" }; uint32_t spans[4] = { 0 }; int good = 1;
    for (int k = 0; k < 4; k++) {
      tim_n = 0; HAL_TIM_Base_Init(&ht[k]); HAL_TIM_Base_Start_IT(&ht[k]);
      uint32_t t0 = HAL_GetTick(); while (tim_n < 6 && HAL_GetTick() - t0 < 1500) { }
      HAL_TIM_Base_Stop_IT(&ht[k]); spans[k] = tim_n >= 6 ? ref_us(tim_t[0], tim_t[5]) : 0u; if (!(tim_n >= 6 && NEAR(spans[k], 500000u, 3))) good = 0;
    }
    REPORT(9, "cfg64.timer_keeps_time", good, "five periods of ST's 6399/999 in us (expect 500000): TIM2 %u, TIM4 %u, TIM6 %u, TIM1 %u", (unsigned)spans[0], (unsigned)spans[1], (unsigned)spans[2], (unsigned)spans[3]);
  }
#if FR_HAS_SPI && defined(FR_SPI_INTERNAL_LOOPBACK)
  {   /* SPI prescaler 64 of a 64 MHz bus is 1 MHz */
    static SPI_HandleTypeDef hs = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_64, 0 } };
    static uint8_t tx[200], rx[200];
    HAL_SPI_Init(&hs);
    uint32_t a = ref_now(); for (int i = 0; i < 20; i++) HAL_SPI_TransmitReceive(&hs, tx, rx, 200, 1000); uint32_t t = ref_us(a, ref_now());
    uint32_t rate = t ? (uint32_t)((uint64_t)20 * 200 * 8 * 1000000ull / t) : 0;
    REPORT(10, "cfg64.spi_rate", NEAR(rate, 1000000u, 12), "4000 bytes in %u us = %u bit/s (ST's 64 MHz / 64 = 1000000)", (unsigned)t, (unsigned)rate);
  }
#else
  REPORT(10, "cfg64.spi_rate", 2, "(build with -DFR_SPI_INTERNAL_LOOPBACK on a board with SPI)");
#endif
#if FR_HAS_I2C
  {   /* ST's Timing word for 100 kHz at a 16 MHz kernel clock (CubeMX: 0x00303D5B); at this clock the layer works its speed out from the believed bus clock */
    static I2C_HandleTypeDef hi = { .Instance = I2C1, .Init = { 0 } };
    hi.Init.Timing = 0x00303D5Bu; hi.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    uint32_t tpr = fr_clk_i2c_tpr(0, 0x00303D5Bu);
    uint32_t hz = HAL_RCC_GetPCLK1Freq() / (1u * (0x3Du + 0x5Bu + 2u));
    uint32_t want = fr_clk.ulp / (10u * hz); want = want ? want - 1u : 0u;
    REPORT(11, "cfg64.i2c_timing", tpr == want, "Timing 0x00303D5B at PCLK %u = %u Hz; timer period %u (expect %u)", (unsigned)HAL_RCC_GetPCLK1Freq(), (unsigned)hz, (unsigned)tpr, (unsigned)want);
  }
#endif

  /* C12 to C14: slow down to HSI 16 MHz and back up (ST's RCC_ClockConfig example does this) */
  st_config(8, RCC_PLLR_DIV2, 0, RCC_SYSCLK_DIV1);
  { uint32_t exp16 = fr_clk_plan_hz(16000000u);
    m = fcc(); REPORT(12, "cfg16.mclk_measured", HAL_RCC_GetHCLKFreq() == 16000000u && fr_clk.mclk == exp16 && NEAR(m, exp16, 1), "HCLK %u real %u measured %u (expect 16000000, %u)", (unsigned)HAL_RCC_GetHCLKFreq(), (unsigned)fr_clk.mclk, (unsigned)m, (unsigned)exp16);
    us = delay_us(100); REPORT(13, "cfg16.delay100", NEAR(us, 100000u, 3), "HAL_Delay(100) took %u us", (unsigned)us);
    us = baud_probe(9600, 100, &bd); REPORT(14, "cfg16.baud9600", NEAR(bd, 9600u, 3), "100 bytes in %u us = %u baud", (unsigned)us, (unsigned)bd); }
  st_config(8, RCC_PLLR_DIV2, 1, RCC_SYSCLK_DIV1);
  m = fcc(); us = delay_us(100); uint32_t us2 = baud_probe(9600, 100, &bd);
  REPORT(15, "cfg64_again", fr_clk.mclk == EXP_64 && NEAR(m, EXP_64, 1) && NEAR(us, 100000u, 3) && NEAR(bd, 9600u, 3), "second switch up: real %u measured %u delay100 %u us baud %u (%u us)", (unsigned)fr_clk.mclk, (unsigned)m, (unsigned)us, (unsigned)bd, (unsigned)us2);

  /* C16: the LL way (ST's Examples_LL RCC_UseHSI_PLLasSystemClock): HSI on, PLL M1 N8 R2, AHB 1, source PLL, then the 1 ms tick */
  st_config(8, RCC_PLLR_DIV2, 0, RCC_SYSCLK_DIV1);                          /* back to HSI first */
  LL_RCC_HSI_Enable(); while (LL_RCC_HSI_IsReady() != 1u) { }
  LL_RCC_PLL_ConfigDomain_SYS(LL_RCC_PLLSOURCE_HSI, LL_RCC_PLLM_DIV_1, 8, LL_RCC_PLLR_DIV_2);
  LL_RCC_PLL_Enable(); LL_RCC_PLL_EnableDomain_SYS(); while (LL_RCC_PLL_IsReady() != 1u) { }
  LL_RCC_SetAHBPrescaler(LL_RCC_SYSCLK_DIV_1);
  LL_RCC_SetSysClkSource(LL_RCC_SYS_CLKSOURCE_PLL); while (LL_RCC_GetSysClkSource() != LL_RCC_SYS_CLKSOURCE_STATUS_PLL) { }
  LL_RCC_SetAPB1Prescaler(LL_RCC_APB1_DIV_1);
  LL_Init1msTick(64000000u); LL_SetSystemCoreClock(64000000u);
  { LL_RCC_ClocksTypeDef f; LL_RCC_GetSystemClocksFreq(&f); m = fcc();
    REPORT(16, "ll.pll64", f.HCLK_Frequency == 64000000u && SystemCoreClock == 64000000u && fr_clk.mclk == EXP_64 && NEAR(m, EXP_64, 1), "LL HCLK %u PCLK1 %u real %u measured %u", (unsigned)f.HCLK_Frequency, (unsigned)f.PCLK1_Frequency, (unsigned)fr_clk.mclk, (unsigned)m); }
  { uint32_t a = ref_now(); LL_mDelay(100); us = ref_us(a, ref_now()); REPORT(17, "ll.mdelay100", NEAR(us, 100000u, 3), "LL_mDelay(100) took %u us", (unsigned)us); }

  /* C18: ST's divide-by-8 SysTick source and HAL_SYSTICK_Config in cycles of the clock the program believes */
  HAL_SYSTICK_Config(SystemCoreClock / 1000u);
  us = delay_us(100); REPORT(18, "systick.config_scaled", NEAR(us, 100000u, 3), "HAL_SYSTICK_Config(SystemCoreClock / 1000) kept the tick at 1 ms: HAL_Delay(100) took %u us", (unsigned)us);

  /* C19: CLK_OUT (MCO). The pin needs a wire to read; the row prints what was set */
  HAL_RCC_MCOConfig(RCC_MCO1, RCC_MCO1SOURCE_SYSCLK, RCC_MCODIV_4);
  REPORT(19, "mco.set", 2, "CLK_OUT set to %u Hz (ULPCLK / 4); read the pin with a counter or analyzer", (unsigned)fr_clk_mco_hz());

  /* C20: keep-registers policy: the program is told the real clock and ST's numbers are used as they are */
  fr_clk_set_policy(1);
  REPORT(20, "policy.registers", HAL_RCC_GetHCLKFreq() == fr_clk.mclk && SystemCoreClock == fr_clk.mclk, "policy 1: HCLK %u = real MCLK %u", (unsigned)HAL_RCC_GetHCLKFreq(), (unsigned)fr_clk.mclk);
  fr_clk_set_policy(0);

  { fr_clk_set_policy(0); st_config(8, RCC_PLLR_DIV2, 0, RCC_SYSCLK_DIV1);        /* back to the boot clock for the last reading */
    uint32_t f = fr_clk_measure_mclk_hz(), d = fcc();
    REPORT(21, "fcc.matches_dwt", NEAR(f, d, 2) && NEAR(f, 16000000u, 3), "the SDK's frequency counter reads %u Hz and the core's cycle counter %u Hz at the 16 MHz clock (the counter is MCLK/4 against LFCLK)", (unsigned)f, (unsigned)d); }
  out("DONE\r\n"); fr_done = 0xD0D0D0D0u;
  for (;;) { }
}

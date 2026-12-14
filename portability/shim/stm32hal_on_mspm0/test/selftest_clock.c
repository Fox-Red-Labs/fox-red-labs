/* Clock self-test for the STM32 HAL layer on an LP-MSPM0 board: ST's RCC calls move the real clock, and everything that depends on the
 * clock follows. Needs no wires (UART and SPI use the chip's internal loopback). One line per row: "C<n> <row> PASS|FAIL <detail>".
 * References: the frequency clock counter (MCLK against LFCLK) and a timer clocked from LFCLK (32.768 kHz, 30.5 us per count).
 * Build: BOARD=mspm0g3507 build.sh selftest_clock test/selftest.syscfg test/selftest_clock.c -DUSE_HAL_DRIVER [-DFR_SPI_INTERNAL_LOOPBACK]
 * BUILDS ONLY until a board agent runs it: expectations are in EXPECTATION-clock-2026-12-08.txt. */
#include <stdio.h>
#include "ti_msp_dl_config.h"

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
/* Each boot ends with one line "COUNT boot=<k> of <n> pass=<p> fail=<f> skip=<s>": the rows this boot printed, counted as check_selftest.py counts them (a line with the word PASS, FAIL or SKIP in it). The checker holds the log to it. */
static unsigned n_p, n_f, n_s;
static void out(const char *s) { n_p += strstr(s, " PASS ") != 0; n_f += strstr(s, " FAIL ") != 0; n_s += strstr(s, " SKIP ") != 0; HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void count_line(int k, int n) { char b[80]; snprintf(b, sizeof b, "COUNT boot=%d of %d pass=%d fail=%d skip=%d\r\n", k, n, (int)n_p, (int)n_f, (int)n_s); out(b); }
static char line[320];
#define REPORT(n, row, ok, ...) do { int ok_ = (int)(ok), l = snprintf(line, sizeof line, "C%d %s %s ", n, row, ok_ == 2 ? "SKIP" : ok_ ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)
/* the frequency counter against the nominal MCLK: 1% on the G boards. The L2228's SYSOSC reads 32.28 to 32.34 MHz in 12 counts of 9 logs (2026-12-08), 0.9% to 1.07% fast, so 2% there */
#ifdef __MSPM0L2228__
#define FCC_PCT 2
#else
#define FCC_PCT 1
#endif
#define NEAR(v, ref, pct) ((uint64_t)(v) * 100u >= (uint64_t)(ref) * (100u - (pct)) && (uint64_t)(v) * 100u <= (uint64_t)(ref) * (100u + (pct)))

/* the 64 MHz ST program asks for, and what this chip can give it */
#if defined(__MSPM0G3507__) || defined(__MSPM0G5187__) || defined(__MSPM0G3519__)
#define EXP_64 64000000u
#elif defined(__MSPM0C1104__)
#define EXP_64 24000000u
#else
#define EXP_64 32000000u
#endif

/* reference timer: TIMG0 from LFCLK, 16 bit, counts down; one count is 30.5 us, the span is 2 s */
static void ref_start(void) {
  DL_Timer_reset(TIMG0); DL_Timer_enablePower(TIMG0); delay_cycles(64);
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_LFCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0 };
  DL_Timer_setClockConfig(TIMG0, &cc);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = 0xFFFF, .startTimer = DL_TIMER_START };
  DL_Timer_initTimerMode(TIMG0, &tc); DL_Timer_enableClock(TIMG0);
}
static uint32_t ref_now(void) { return (0xFFFFu - DL_Timer_getTimerCount(TIMG0)) & 0xFFFFu; }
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
static uint32_t fcc(void) { return fr_clk_measure_mclk_hz(); }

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
#ifdef __MSPM0L2228__
  uint32_t cause = fr_pwr_reset_cause();   /* the L2228 layer already read (and so cleared) the chip's cause register at start-up */
#else
  uint32_t cause = (uint32_t)DL_SYSCTL_getResetCause();
#endif
  HAL_UART_Init(&huart);
  ref_start();
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-clock reset_cause=0x%x mclk=%u ulp=%u\r\n", (unsigned)cause, (unsigned)fr_clk.mclk, (unsigned)fr_clk.ulp); out(line);
  uint32_t m, us, bd, boot_hz = fr_clk.mclk;

  /* C1 to C4: the clock SysConfig set, before any ST clock call */
  REPORT(1, "boot.reads", SystemCoreClock == boot_hz && HAL_RCC_GetHCLKFreq() == boot_hz && HAL_RCC_GetSysClockFreq() == boot_hz, "SystemCoreClock %u HCLK %u SYSCLK %u, chip %u", (unsigned)SystemCoreClock, (unsigned)HAL_RCC_GetHCLKFreq(), (unsigned)HAL_RCC_GetSysClockFreq(), (unsigned)boot_hz);
  m = fcc(); REPORT(2, "boot.mclk_measured", NEAR(m, boot_hz, FCC_PCT), "frequency counter %u Hz against %u", (unsigned)m, (unsigned)boot_hz);
  us = delay_us(100); REPORT(3, "boot.delay100", NEAR(us, 100000u, 3), "HAL_Delay(100) took %u us on the LFCLK timer", (unsigned)us);
  us = baud_probe(9600, 100, &bd); REPORT(4, "boot.baud9600", NEAR(bd, 9600u, 3), "100 bytes in %u us = %u baud", (unsigned)us, (unsigned)bd);

  /* C5 to C9: ST asks for 64 MHz (HSI 16 * 8 / 2); the chip gives EXP_64 and the program is told 64 MHz */
  st_config(8, RCC_PLLR_DIV2, 1, RCC_SYSCLK_DIV1);
  REPORT(5, "cfg64.reads", HAL_RCC_GetHCLKFreq() == 64000000u && SystemCoreClock == 64000000u && fr_clk.mclk == EXP_64, "HCLK %u SystemCoreClock %u real MCLK %u (expect 64000000, 64000000, %u)", (unsigned)HAL_RCC_GetHCLKFreq(), (unsigned)SystemCoreClock, (unsigned)fr_clk.mclk, (unsigned)EXP_64);
  m = fcc(); REPORT(6, "cfg64.mclk_measured", NEAR(m, EXP_64, FCC_PCT), "frequency counter %u Hz against %u", (unsigned)m, (unsigned)EXP_64);
  us = delay_us(100); REPORT(7, "cfg64.delay100", NEAR(us, 100000u, 3), "HAL_Delay(100) took %u us", (unsigned)us);
  us = baud_probe(9600, 100, &bd); REPORT(8, "cfg64.baud9600", NEAR(bd, 9600u, 3), "100 bytes in %u us = %u baud (ULPCLK %u)", (unsigned)us, (unsigned)bd, (unsigned)fr_clk.ulp);
  {   /* a timer the way CubeMX writes it for 64 MHz: prescaler 6399 (10 kHz), period 999 (100 ms) */
    static TIM_HandleTypeDef ht = { .Instance = TIM2, .Init = { 6399, 0, 999, 0, 0, 0 } };
    tim_n = 0; HAL_TIM_Base_Init(&ht); HAL_TIM_Base_Start_IT(&ht);
    uint32_t t0 = HAL_GetTick(); while (tim_n < 6 && HAL_GetTick() - t0 < 1500) { }
    HAL_TIM_Base_Stop_IT(&ht);
    uint32_t span = ref_us(tim_t[0], tim_t[5]);       /* five periods */
    REPORT(9, "cfg64.timer_keeps_time", tim_n >= 6 && NEAR(span, 500000u, 3), "five periods of ST's 6399/999 took %u us (expect 500000); %u updates", (unsigned)span, (unsigned)tim_n);
  }
#if FR_HAS_SPI && defined(FR_SPI_INTERNAL_LOOPBACK)
  {   /* SPI prescaler 64 of a 64 MHz bus is 1 MHz. The loop sends a byte, waits for its echo and sends the next, so the software gap (about one bit time, measured 1.05 to 1.15 us at 1 MHz in
         6 logs on two boards: 36132 to 36682 us for 4000 bytes) puts a throughput read 11.4 to 12.8 percent below the clock. The window is therefore 15 percent below to 5 percent above; the
         faults it must catch read 1.58 and 1.67 Mbit/s (the wrong source clock), 16 Mbit/s (the divider ignored) or 0.5 (a doubled divider). */
    static SPI_HandleTypeDef hs = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_64, 0 } };
    static uint8_t tx[200], rx[200];
    HAL_SPI_Init(&hs);
    uint32_t a = ref_now(); for (int i = 0; i < 20; i++) HAL_SPI_TransmitReceive(&hs, tx, rx, 200, 1000); uint32_t t = ref_us(a, ref_now());
    uint32_t rate = t ? (uint32_t)((uint64_t)20 * 200 * 8 * 1000000ull / t) : 0;
    uint32_t scr = DL_SPI_getBitRateSerialClockDivider(FR_DLSPI(SPI1));
#ifdef __MSPM0L2228__
    /* Measured 2026-12-08 (test/clk_spi_slope_l2228.c, CLOCKS.md): the SPI block runs from ULPCLK (32.3 MHz measured) and the divider gives 1.01 MHz on the wire; the byte-by-byte loop sees
       about 0.80 to 0.85 Mbit/s because the block idles about 1.4 serial-clock periods between 8-bit frames and the loop adds its own. So the check is the divider's rate on the measured clock
       (within 5% of ST's 1 Mbit/s) and an effective rate between 75% and 100% of it. */
    uint64_t wire = (uint64_t)fcc() / (2u * (scr + 1u));
    int rate_ok = NEAR(wire, 1000000u, 5) && (uint64_t)rate * 100u >= wire * 75u && rate <= wire;
#else
    int rate_ok = rate >= 850000u && rate <= 1050000u;       /* ST's 64 MHz / 64 = 1 Mbit/s; the byte gap reads up to 15 percent low, never more than 5 percent high */
#endif
    REPORT(10, "cfg64.spi_rate", rate_ok, "4000 bytes in %u us = %u bit/s (ST's 64 MHz / 64 = 1000000); divider register %u (ULPCLK / (2 * (%u + 1)) = %u bit/s)", (unsigned)t, (unsigned)rate, (unsigned)scr, (unsigned)scr, (unsigned)(fr_clk.ulp / (2u * (scr + 1u))));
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
  REPORT(15, "cfg64_again", fr_clk.mclk == EXP_64 && NEAR(m, EXP_64, FCC_PCT) && NEAR(us, 100000u, 3) && NEAR(bd, 9600u, 3), "second switch up: real %u measured %u delay100 %u us baud %u (%u us)", (unsigned)fr_clk.mclk, (unsigned)m, (unsigned)us, (unsigned)bd, (unsigned)us2);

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
    REPORT(16, "ll.pll64", f.HCLK_Frequency == 64000000u && SystemCoreClock == 64000000u && fr_clk.mclk == EXP_64 && NEAR(m, EXP_64, FCC_PCT), "LL HCLK %u PCLK1 %u real %u measured %u", (unsigned)f.HCLK_Frequency, (unsigned)f.PCLK1_Frequency, (unsigned)fr_clk.mclk, (unsigned)m); }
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

  count_line(1, 1);
  out("DONE\r\n");
  for (;;) { }
}

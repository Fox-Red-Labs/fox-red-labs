/* 80 MHz on the LP-MSPM0G3519: ST code asks for 80 MHz the way CubeMX writes it for a faster STM32 (HSI 16 MHz * N 10 / R 2); the chip has SYSPLL and runs 80 MHz.
 * Rows K1 to K5: what the layer reports, the frequency counter, a 100 ms delay on the LFCLK timer, 9600 baud, then back to ST's 64 MHz. Expectation: all PASS.
 * Build: BOARD=mspm0g3519 build.sh clock80_g3519 boards/mspm0g3519/selftest.syscfg test/clock80_g3519.c -DUSE_HAL_DRIVER */
#include <stdio.h>
#include "ti_msp_dl_config.h"

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static char line[200];
#define REPORT(n, row, ok, ...) do { int ok_ = (int)(ok), l = snprintf(line, sizeof line, "K%d %s %s ", n, row, ok_ == 2 ? "SKIP" : ok_ ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)
#define NEAR(v, ref, pct) ((uint64_t)(v) * 100u >= (uint64_t)(ref) * (100u - (pct)) && (uint64_t)(v) * 100u <= (uint64_t)(ref) * (100u + (pct)))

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
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart); ref_start();
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-clock80 mclk=%u ulp=%u\r\n", (unsigned)fr_clk.mclk, (unsigned)fr_clk.ulp); out(line);
  uint32_t m, us, bd;
  st_config(10, RCC_PLLR_DIV2, 1, RCC_SYSCLK_DIV1);
  REPORT(1, "cfg80.reads", HAL_RCC_GetHCLKFreq() == 80000000u && SystemCoreClock == 80000000u && fr_clk.mclk == 80000000u, "HCLK %u SystemCoreClock %u real MCLK %u ULPCLK %u (expect 80000000 for all three)", (unsigned)HAL_RCC_GetHCLKFreq(), (unsigned)SystemCoreClock, (unsigned)fr_clk.mclk, (unsigned)fr_clk.ulp);
  m = fr_clk_measure_mclk_hz(); REPORT(2, "cfg80.mclk_measured", NEAR(m, 80000000u, 1), "frequency counter %u Hz against 80000000", (unsigned)m);
  us = delay_us(100); REPORT(3, "cfg80.delay100", NEAR(us, 100000u, 3), "HAL_Delay(100) took %u us on the LFCLK timer", (unsigned)us);
  us = baud_probe(9600, 100, &bd); REPORT(4, "cfg80.baud9600", NEAR(bd, 9600u, 3), "100 bytes in %u us = %u baud (ULPCLK %u)", (unsigned)us, (unsigned)bd, (unsigned)fr_clk.ulp);
  st_config(8, RCC_PLLR_DIV2, 1, RCC_SYSCLK_DIV1);
  m = fr_clk_measure_mclk_hz(); REPORT(5, "cfg64_after.mclk_measured", NEAR(m, 64000000u, 1) && fr_clk.mclk == 64000000u, "back to ST's 64 MHz: frequency counter %u Hz, MCLK %u", (unsigned)m, (unsigned)fr_clk.mclk);
  out("DONE\r\n"); for (;;) { }
}

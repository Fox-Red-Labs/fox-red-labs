/* Busy-system image for the STM32 HAL layer: several features run at the same time for about 6 seconds, ST HAL calls only (plus the chip's UART and
 * SPI internal loopbacks, so no wires). Together: UART interrupt transmit and receive, SPI "DMA" transmit-receive, ADC (timer-triggered DMA on the
 * G5187, interrupt conversions elsewhere) on the temperature channel, a PWM output, a 500 Hz timer interrupt, I2C calls to an empty bus, the SysTick
 * time base, and one ST clock change (HSI to the PLL rate at 2 s, then to HSI 16 MHz at 4 s) while they run.
 * Each feature keeps its own counters and error flag; at the end one line per feature ("B<n> <name> PASS|FAIL|SKIP ...") and a COUNT line.
 * fr_busy_mask (a word in RAM) switches features off: bit n is feature n (0 UART, 1 SPI, 2 ADC, 3 PWM, 4 timer, 5 I2C, 6 clock change). The runner
 * (examples/run_busy.sh) sets it through the debugger after start-up and before main, so a failing combination is narrowed without a reflash.
 * Build: BOARD=<board> build.sh system_busy <board syscfg> test/system_busy.c -DUSE_HAL_DRIVER -DFR_SPI_INTERNAL_LOOPBACK */
#include <stdio.h>
#include "ti_msp_dl_config.h"

#ifndef FR_BUSY_MASK_DEFAULT
#define FR_BUSY_MASK_DEFAULT 0xFFFFFFFFu
#endif
volatile uint32_t fr_busy_mask __attribute__((used)) = FR_BUSY_MASK_DEFAULT;
#define ON(b) ((fr_busy_mask >> (b)) & 1u)
#define RUN_MS 6000u
#define SWITCH1_MS 2000u
#define SWITCH2_MS 4000u

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
#if FR_HAS_I2C
static I2C_HandleTypeDef hi2c = { .Instance = I2C1, .Init = { 100000, 0, 0, I2C_ADDRESSINGMODE_7BIT } };
#endif
#if FR_HAS_SPI
static SPI_HandleTypeDef hspi = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_16, 0 } };
#endif
static ADC_HandleTypeDef hadc = { .Instance = ADC1 };
static TIM_HandleTypeDef htim6 = { .Instance = TIM6, .Init = { 3199, 0, 19, 0, 0, 0 } };    /* 2 ms at 32 MHz: 500 Hz */
static TIM_HandleTypeDef htim1 = { .Instance = TIM1, .Init = { 31, 0, 999, 0, 0, 0 } };     /* PWM, 1 kHz at 32 MHz */

static unsigned n_p, n_f, n_s;
static void out(const char *s) { n_p += strstr(s, " PASS ") != 0; n_f += strstr(s, " FAIL ") != 0; n_s += strstr(s, " SKIP ") != 0; HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void count_line(int k, int n) { char b[80]; snprintf(b, sizeof b, "COUNT boot=%d of %d pass=%d fail=%d skip=%d\r\n", k, n, (int)n_p, (int)n_f, (int)n_s); out(b); }
static char line[260];
#define REPORT(n, row, state, ...) do { int l = snprintf(line, sizeof line, "B%d %s %s ", n, row, state); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)
#define PF(ok) ((ok) ? "PASS" : "FAIL")

#define NEAR(v, ref, pct) ((uint64_t)(v) * 100u >= (uint64_t)(ref) * (100u - (pct)) && (uint64_t)(v) * 100u <= (uint64_t)(ref) * (100u + (pct)))

/* ---- per-feature state ---- */
static volatile uint32_t tim_n, uart_tx_done, uart_rx_done, spi_cb_n, adc_cb_n, adc_half_n;
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { if (h == &htim6) tim_n++; }
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { (void)h; uart_tx_done++; }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { (void)h; uart_rx_done++; }
void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *h) { (void)h; spi_cb_n++; }
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h) { (void)h; adc_cb_n++; }
void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *h) { (void)h; adc_half_n++; }

static uint32_t tim_mark[2], tk_mark[2], belief[3], phase_now, spi_min_us[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu }; static int hold;                                       /* 1 while the clock changes: no feature starts a new transfer */
static struct { uint32_t n, err, bytes; uint32_t first_err_t; } f_uart, f_spi, f_adc, f_i2c, f_pwm;
static uint32_t u_t0, u_state, a_state, a_t0, a_seq;
static uint8_t u_tx[16], u_rx[16], s_tx[32], s_rx[32];
#ifdef __MSPM0G5187__
static DMA_HandleTypeDef hdmad; static TIM_HandleTypeDef htim2 = { .Instance = TIM2, .Init = { 31, 0, 999, 0, 0, 0 } }; static uint16_t abuf[64];
#endif

static void note_err(typeof(f_uart) *f, uint32_t t) { if (!f->err) f->first_err_t = t; f->err++; }

static void uart_step(uint32_t now) {
  if (u_state == 0) {
    if (hold) return;
    for (int i = 0; i < 16; i++) { u_tx[i] = (uint8_t)(f_uart.n * 7u + (uint32_t)i * 13u + 1u); u_rx[i] = 0; }
    uart_rx_done = uart_tx_done = 0;
    if (HAL_UART_Receive_IT(&huart, u_rx, 16) != HAL_OK || HAL_UART_Transmit_IT(&huart, u_tx, 16) != HAL_OK) { note_err(&f_uart, now); HAL_UART_Abort(&huart); return; }
    u_t0 = now; u_state = 1;
  } else if (uart_rx_done && uart_tx_done) {
    if (memcmp(u_tx, u_rx, 16)) note_err(&f_uart, now);
    f_uart.n++; f_uart.bytes += 16; u_state = 0;
  } else if (now - u_t0 > 50) { note_err(&f_uart, now); HAL_UART_Abort(&huart); u_state = 0; f_uart.n++; }
}
#if FR_HAS_SPI
static void spi_step(uint32_t now) {
  if (hold) return;
  for (int i = 0; i < 32; i++) { s_tx[i] = (uint8_t)(f_spi.n * 5u + (uint32_t)i * 3u); s_rx[i] = 0xEE; }
  uint32_t c0 = spi_cb_n, tk0 = uwTick, v0 = SysTick->VAL;
  HAL_StatusTypeDef r = HAL_SPI_TransmitReceive_DMA(&hspi, s_tx, s_rx, 32);
  uint32_t v1 = SysTick->VAL;      /* SysTick counts down: the transfer's CPU cycles, when the tick did not change meanwhile */
  if (uwTick == tk0 && v0 > v1) { uint32_t us = (uint32_t)((uint64_t)(v0 - v1) * 1000000u / fr_clk.mclk); if (us < spi_min_us[phase_now]) spi_min_us[phase_now] = us; }
  if (r != HAL_OK || memcmp(s_tx, s_rx, 32) || spi_cb_n != c0 + 1u) note_err(&f_spi, now);
  f_spi.n++; f_spi.bytes += 32;
}
#endif
static void adc_step(uint32_t now) {
#ifdef __MSPM0G5187__
  (void)now;       /* the timer and DMA run on their own: the callbacks are the count (checked at the end) */
#else
  if (a_state == 0) {
    if (hold) return;
    adc_cb_n = 0; if (HAL_ADC_Start_IT(&hadc) != HAL_OK) { note_err(&f_adc, now); return; }
    a_t0 = now; a_state = 1;
  } else if (adc_cb_n) {
    uint32_t v = HAL_ADC_GetValue(&hadc); HAL_ADC_Stop_IT(&hadc);
    if (v == 0 || v > 4095) note_err(&f_adc, now);
    f_adc.n++; a_state = 0;
  } else if (now - a_t0 > 20) { note_err(&f_adc, now); HAL_ADC_Stop_IT(&hadc); a_state = 0; f_adc.n++; }
#endif
}
static void pwm_step(uint32_t now) {
  uint32_t c1 = __HAL_TIM_GET_COUNTER(&htim1); delay_cycles(200); uint32_t c2 = __HAL_TIM_GET_COUNTER(&htim1);
  f_pwm.n++;
  if (c1 == c2 || c1 > 1100u || c2 > 1100u || __HAL_TIM_GET_COMPARE(&htim1, TIM_CHANNEL_1) != 250u) note_err(&f_pwm, now);
}
#if FR_HAS_I2C
static void i2c_step(uint32_t now) {
  if (hold) return;
  uint8_t z = 0; uint32_t t0 = HAL_GetTick();
  HAL_StatusTypeDef r = HAL_I2C_Master_Transmit(&hi2c, 0x3C << 1, &z, 1, 20);      /* an empty bus: HAL_ERROR at the no-acknowledge, or HAL_TIMEOUT after 20 ms where the pads give none (LP-MSPM0L2228) */
  if (r == HAL_OK || HAL_GetTick() - t0 >= 60u) note_err(&f_i2c, now);
  f_i2c.n++;
}
#endif

static void st_config(uint32_t src_pll) {      /* ST's NUCLEO-G071RB SystemClock_Config shape: HSI 16 MHz, PLL M1 * N8 / R2 = 64 MHz asked */
  RCC_OscInitTypeDef o = {0}; RCC_ClkInitTypeDef c = {0};
  o.OscillatorType = RCC_OSCILLATORTYPE_HSI; o.HSIState = RCC_HSI_ON; o.HSIDiv = RCC_HSI_DIV1; o.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  o.PLL.PLLState = src_pll ? RCC_PLL_ON : RCC_PLL_OFF; o.PLL.PLLSource = RCC_PLLSOURCE_HSI; o.PLL.PLLM = RCC_PLLM_DIV1; o.PLL.PLLN = 8; o.PLL.PLLR = RCC_PLLR_DIV2; o.PLL.PLLP = RCC_PLLP_DIV2;
  HAL_RCC_OscConfig(&o);
  c.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1;
  c.SYSCLKSource = src_pll ? RCC_SYSCLKSOURCE_PLLCLK : RCC_SYSCLKSOURCE_HSI; c.AHBCLKDivider = RCC_SYSCLK_DIV1; c.APB1CLKDivider = RCC_HCLK_DIV1;
  HAL_RCC_ClockConfig(&c, 2u);
}
static struct { uint32_t n, err; uint32_t detail_hz[2]; } f_clk;
static void step_all(uint32_t now) {
  if (ON(0)) uart_step(now);
#if FR_HAS_SPI
  if (ON(1)) spi_step(now);
#endif
  if (ON(2)) adc_step(now);
  if (ON(3)) pwm_step(now);
#if FR_HAS_I2C
  if (ON(5)) i2c_step(now);
#endif
}
static void clock_change(uint32_t pll, uint32_t exp_real) {
  tim_mark[pll ? 0 : 1] = tim_n; tk_mark[pll ? 0 : 1] = HAL_GetTick(); hold = 1; uint32_t t0 = HAL_GetTick();
  while (HAL_GetTick() - t0 < 100u && (u_state || a_state)) step_all(HAL_GetTick());      /* let a transfer that is in flight finish */
  st_config(pll);
  uint32_t m = fr_clk_measure_mclk_hz();
  f_clk.n++;
  if (fr_clk.mclk != exp_real || (m && !NEAR(m, exp_real, 2))) f_clk.err++;
  f_clk.detail_hz[pll ? 0 : 1] = m; belief[pll ? 1 : 2] = SystemCoreClock;
  hold = 0;
}

int main(void) {
  SYSCFG_DL_init();
  HAL_Init();
#ifdef __MSPM0L2228__
  uint32_t cause = fr_pwr_reset_cause();
#else
  uint32_t cause = (uint32_t)DL_SYSCTL_getResetCause();
#endif
  HAL_UART_Init(&huart);
  uint32_t mask = fr_busy_mask;
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-busy reset_cause=0x%x mask=0x%x\r\n", (unsigned)cause, (unsigned)mask); out(line);

  /* set-up of the features that are on */
  if (ON(0)) {
#if defined(FR_UART_TX_PINCM)
    DL_GPIO_initDigitalInput(FR_UART_TX_PINCM);       /* the loopback joins TX to RX inside the block; the pad would still show the traffic on the console port */
#elif defined(IOMUX_PINCM21)
    DL_GPIO_initDigitalInput(IOMUX_PINCM21);
#endif
    DL_UART_Main_enableLoopbackMode(FR_DLUART(FR_UART0));
  }
#if FR_HAS_SPI
  if (ON(1)) HAL_SPI_Init(&hspi);
#endif
#if FR_HAS_I2C
  if (ON(5)) HAL_I2C_Init(&hi2c);
#endif
  if (ON(2)) {
    ADC_ChannelConfTypeDef cc = { ADC_CHANNEL_TEMPSENSOR, 1, ADC_SAMPLETIME_DEFAULT };
    HAL_ADC_Init(&hadc);
#ifdef __MSPM0G5187__
    TIM_MasterConfigTypeDef mc = { .MasterOutputTrigger = TIM_TRGO_UPDATE };
    hdmad.Init.Mode = DMA_CIRCULAR; hdmad.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD; hdmad.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD; hdmad.Init.MemInc = DMA_MINC_ENABLE;
    __HAL_LINKDMA(&hadc, DMA_Handle, hdmad);
    HAL_TIM_Base_Init(&htim2); HAL_TIMEx_MasterConfigSynchronization(&htim2, &mc);
    hadc.Init.Resolution = ADC_RESOLUTION_12B; hadc.Init.ContinuousConvMode = DISABLE; hadc.Init.DMAContinuousRequests = ENABLE;
    hadc.Init.ExternalTrigConv = ADC_EXTERNALTRIG_T2_TRGO; hadc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_RISING;
    HAL_ADC_Init(&hadc); HAL_ADC_ConfigChannel(&hadc, &cc);
    for (int i = 0; i < 64; i++) abuf[i] = 0xA5A5;
    HAL_ADC_Start_DMA(&hadc, (uint32_t *)abuf, 64); HAL_TIM_Base_Start(&htim2);
#else
    if (HAL_ADC_ConfigChannel(&hadc, &cc) != HAL_OK) f_adc.err++;
#endif
  }
  if (ON(3)) {
    TIM_OC_InitTypeDef oc = { TIM_OCMODE_PWM1, 250, TIM_OCPOLARITY_HIGH, TIM_OCNPOLARITY_HIGH, TIM_OCFAST_DISABLE, 0, 0 };
    HAL_TIM_PWM_Init(&htim1); HAL_TIM_PWM_ConfigChannel(&htim1, &oc, TIM_CHANNEL_1);
    if (HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1) != HAL_OK) f_pwm.err++;
  }
  if (ON(4)) { HAL_TIM_Base_Init(&htim6); HAL_TIM_Base_Start_IT(&htim6); }

  /* the run */
  uint32_t t_start = HAL_GetTick(), phase = 0, tim_start = tim_n; belief[0] = belief[1] = belief[2] = SystemCoreClock;
  uint32_t adc_n0 = adc_cb_n, adc_h0 = adc_half_n;
  for (;;) {
    uint32_t now = HAL_GetTick() - t_start;
    if (now >= RUN_MS) break;
    if (ON(6) && phase == 0 && now >= SWITCH1_MS) { clock_change(1, fr_clk_plan_hz(64000000u)); phase = 1; }
    if (ON(6) && phase == 1 && now >= SWITCH2_MS) { clock_change(0, fr_clk_plan_hz(16000000u)); phase = 2; }
    phase_now = phase;
    step_all(now);
  }
  uint32_t ms = HAL_GetTick() - t_start, tcount = tim_n - tim_start;
  uint32_t adc_total = (adc_cb_n - adc_n0) + (adc_half_n - adc_h0);
  /* stop and read back, at the clock the run ended on */
  if (ON(4)) HAL_TIM_Base_Stop_IT(&htim6);
  if (ON(3)) HAL_TIM_PWM_Stop(&htim1, TIM_CHANNEL_1);
#ifdef __MSPM0G5187__
  if (ON(2)) { HAL_TIM_Base_Stop(&htim2); HAL_ADC_Stop_DMA(&hadc); }
#endif
  uint32_t wait = HAL_GetTick(); while (u_state && HAL_GetTick() - wait < 100u) uart_step(HAL_GetTick());
  if (ON(0)) { DL_UART_Main_disableLoopbackMode(FR_DLUART(FR_UART0)); while (!DL_UART_Main_isRXFIFOEmpty(FR_DLUART(FR_UART0))) (void)DL_UART_Main_receiveData(FR_DLUART(FR_UART0)); HAL_UART_Init(&huart); }

  snprintf(line, sizeof line, "run %u ms, mask 0x%x, clock changes %u\r\n", (unsigned)ms, (unsigned)mask, (unsigned)f_clk.n); out(line);
  /* phases: boot clock, PLL rate, HSI 16 MHz. A timer set up at the boot clock runs at the ratio of the clocks the program believes in once the program moves the clock (as on ST), so the expected counts use the SysTick time of each phase scaled by that ratio. */
  uint32_t t_end = t_start + ms, dur[3], eff_ms = 0;
  dur[0] = ON(6) ? tk_mark[0] - t_start : ms; dur[1] = ON(6) ? tk_mark[1] - tk_mark[0] : 0; dur[2] = ON(6) ? t_end - tk_mark[1] : 0;
  for (int k = 0; k < 3; k++) eff_ms += (uint32_t)((uint64_t)dur[k] * belief[k] / belief[0]);
  uint32_t sec10 = ms / 100u ? ms / 100u : 1u;     /* tenths of a second, for the rates */
  if (!ON(0)) REPORT(1, "uart.it_loopback", "SKIP", "masked off");
  else REPORT(1, "uart.it_loopback", PF(f_uart.n >= 50 && !f_uart.err), "%u frames of 16 bytes, %u errors (first at %u ms), %u bytes/s", (unsigned)f_uart.n, (unsigned)f_uart.err, (unsigned)f_uart.first_err_t, (unsigned)(f_uart.bytes * 10u / sec10));
#if FR_HAS_SPI
  if (!ON(1)) REPORT(2, "spi.dma_loopback", "SKIP", "masked off");
  else {   /* the bit rate follows the clock the program believes in: ST's SPI_BAUDRATEPRESCALER_16 of 32, 64 and 16 MHz is 2, 4 and 1 Mbit/s, so 32 bytes cannot take less than 256 bits / rate; a serial block left in the wrong mode after a clock change ran 16 times too fast */
    int rate_ok = 1; uint32_t wire_us[3];
    for (int k = 0; k < 3; k++) { wire_us[k] = (uint32_t)(256ull * 16u * 1000000u / belief[k]); if (spi_min_us[k] != 0xFFFFFFFFu && dur[k] > 500u && spi_min_us[k] * 100u < wire_us[k] * 85u) rate_ok = 0; }
    REPORT(2, "spi.dma_loopback", PF(f_spi.n >= 50 && !f_spi.err && rate_ok), "%u transfers of 32 bytes, %u errors (first at %u ms), %u bytes/s; shortest transfer per phase (boot clock, PLL rate, HSI 16) %u %u %u us against a wire time of %u %u %u us at ST's bit rate", (unsigned)f_spi.n, (unsigned)f_spi.err, (unsigned)f_spi.first_err_t, (unsigned)(f_spi.bytes * 10u / sec10), (unsigned)spi_min_us[0], (unsigned)spi_min_us[1], (unsigned)spi_min_us[2], (unsigned)wire_us[0], (unsigned)wire_us[1], (unsigned)wire_us[2]); }
#else
  REPORT(2, "spi.dma_loopback", "SKIP", "no SPI on this board");
#endif
  if (!ON(2)) REPORT(3, "adc.temperature", "SKIP", "masked off");
#ifdef __MSPM0G5187__
  else { uint32_t mn = 0xFFFF, left = 0; for (int i = 0; i < 64; i++) { if (abuf[i] < mn) mn = abuf[i]; if (abuf[i] == 0xA5A5) left++; }
    uint32_t exp = eff_ms / 32u; /* 1 kHz trigger at the boot clock, 32 samples per callback; the trigger timer follows the clock like the 2 ms timer */
    REPORT(3, "adc.timer_dma_temperature", PF(f_adc.err == 0 && NEAR(adc_total, exp, 8) && left == 0 && mn > 100), "%u DMA callbacks in %u ms (expect %u from the program's clock in each phase), buffer min %u, %u cells at the fill, %u samples/s", (unsigned)adc_total, (unsigned)ms, (unsigned)exp, (unsigned)mn, (unsigned)left, (unsigned)(adc_total * 320u / sec10)); }
#else
  else REPORT(3, "adc.it_temperature", PF(f_adc.n >= 20 && !f_adc.err), "%u conversions, %u errors (first at %u ms), %u samples/s", (unsigned)f_adc.n, (unsigned)f_adc.err, (unsigned)f_adc.first_err_t, (unsigned)(f_adc.n * 10u / sec10));
#endif
  if (!ON(3)) REPORT(4, "pwm.counter_runs", "SKIP", "masked off");
  else REPORT(4, "pwm.counter_runs", PF(f_pwm.n >= 20 && !f_pwm.err), "%u checks of the counter (moving, within the period, compare 250), %u errors (first at %u ms)", (unsigned)f_pwm.n, (unsigned)f_pwm.err, (unsigned)f_pwm.first_err_t);
  if (!ON(4)) REPORT(5, "timer.irq_and_tick", "SKIP", "masked off");
  else {   /* an ST timer set up at the boot clock keeps its register numbers when the program moves the clock, so it runs at the ratio of the clocks the program believes in; SysTick stays 1 ms. The count per phase is held to that. */
    uint32_t cnt[3], expc[3]; int worst = 0;
    cnt[0] = (ON(6) ? tim_mark[0] : tim_n) - tim_start; cnt[1] = ON(6) ? tim_mark[1] - tim_mark[0] : 0; cnt[2] = ON(6) ? tim_n - tim_mark[1] : 0;
    for (int k = 0; k < 3; k++) { expc[k] = (uint32_t)((uint64_t)dur[k] / 2u * belief[k] / belief[0]);
      if (dur[k] > 500u) { int d = (int)((int64_t)((int32_t)cnt[k] - (int32_t)expc[k]) * 1000 / (int32_t)expc[k]); if (d < 0) d = -d; if (d > worst) worst = d; } }
    REPORT(5, "timer.irq_and_tick", PF(tcount > 100 && worst < 30), "%u interrupts in %u SysTick ms; per phase (boot clock, PLL rate, HSI 16) %u %u %u against %u %u %u expected from SysTick and the program's clock; worst %d.%d%%, %u interrupts/s", (unsigned)tcount, (unsigned)ms, (unsigned)cnt[0], (unsigned)cnt[1], (unsigned)cnt[2], (unsigned)expc[0], (unsigned)expc[1], (unsigned)expc[2], worst / 10, worst % 10, (unsigned)(tcount * 10u / sec10)); }
#if FR_HAS_I2C
  if (!ON(5)) REPORT(6, "i2c.empty_bus", "SKIP", "masked off");
  else REPORT(6, "i2c.empty_bus", PF(f_i2c.n >= 50 && !f_i2c.err), "%u calls to an empty bus, %u errors (first at %u ms), %u calls/s", (unsigned)f_i2c.n, (unsigned)f_i2c.err, (unsigned)f_i2c.first_err_t, (unsigned)(f_i2c.n * 10u / sec10));
#else
  REPORT(6, "i2c.empty_bus", "SKIP", "no I2C on this board");
#endif
  if (!ON(6)) REPORT(7, "clock.st_change", "SKIP", "masked off");
  else REPORT(7, "clock.st_change", PF(f_clk.n == 2 && !f_clk.err), "%u changes, %u wrong; measured MCLK at the PLL rate %u Hz, at HSI 16 %u Hz", (unsigned)f_clk.n, (unsigned)f_clk.err, (unsigned)f_clk.detail_hz[0], (unsigned)f_clk.detail_hz[1]);
  count_line(1, 1);
  out("DONE\r\n");
  for (;;) { }
}

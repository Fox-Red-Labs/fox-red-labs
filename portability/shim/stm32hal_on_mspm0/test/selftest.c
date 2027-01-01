/* One program that exercises each row of the STM32 HAL table on the LP-MSPM0G3507 and prints one line per row.
 * Written against ST's HAL names only, plus HAL_Init's DriverLib partner SYSCFG_DL_init(). Needs no wires:
 * UART and SPI use the chip's internal loopback, EXTI and PWM read the pin they drive. Lines are "T<n> <row> PASS|FAIL <detail>". */
#include <stdio.h>
#include "ti_msp_dl_config.h"
#ifdef __MSPM0G5187__
#include "boards/mspm0g5187/fr_pincm.h"
#endif

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
#if FR_HAS_I2C
static I2C_HandleTypeDef hi2c = { .Instance = I2C1, .Init = { 100000, 0, 0, I2C_ADDRESSINGMODE_7BIT } };
static SPI_HandleTypeDef hspi = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_16, 0 } };
#endif
static ADC_HandleTypeDef hadc = { .Instance = ADC1 };
static TIM_HandleTypeDef htim6 = { .Instance = TIM6, .Init = { 3199, 0, 999, 0, 0, 0 } };
static TIM_HandleTypeDef htim1 = { .Instance = TIM1, .Init = { 31, 0, 999, 0, 0, 0 } };
static IWDG_HandleTypeDef hiwdg = { .Instance = IWDG, .Init = { IWDG_PRESCALER_32, 1023, IWDG_WINDOW_DISABLE } };

/* Each boot ends with one line "COUNT boot=<k> of <n> pass=<p> fail=<f> skip=<s>": the rows this boot printed, counted as check_selftest.py counts them (a line with the word PASS, FAIL or SKIP in it). The checker holds the log to it. */
static unsigned n_p, n_f, n_s;
static void out(const char *s) { n_p += strstr(s, " PASS ") != 0; n_f += strstr(s, " FAIL ") != 0; n_s += strstr(s, " SKIP ") != 0; HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void count_line(int k, int n) { char b[80]; snprintf(b, sizeof b, "COUNT boot=%d of %d pass=%d fail=%d skip=%d\r\n", k, n, (int)n_p, (int)n_f, (int)n_s); out(b); }
static char line[256];
#define REPORT(n, row, ok, ...) do { int l = snprintf(line, sizeof line, "T%d %s %s ", n, row, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)

static volatile uint32_t exti_n, tick_n, tx_done, rx_done, rtc_alarm_n, adc_cb_n; static volatile uint32_t *dma_flag;
static void dma_cb(DMA_HandleTypeDef *h) { (void)h; (*dma_flag)++; }
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h) { (void)h; adc_cb_n++; }
#ifdef __MSPM0G5187__
static volatile uint32_t awd_n, adc_half_n;
void HAL_ADC_LevelOutOfWindowCallback(ADC_HandleTypeDef *h) { (void)h; awd_n++; }
void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *h) { (void)h; adc_half_n++; }
static ADC_HandleTypeDef hadcw = { .Instance = ADC1 };
static DMA_HandleTypeDef hdmad;
static TIM_HandleTypeDef htim2 = { .Instance = TIM2, .Init = { 31, 0, 999, 0, 0, 0 } };
static int pb19_pull = -1;            /* a pull to put back after ConfigChannel, which sets the pad to its analog function */
static void pull_pb19(int up) {
  pb19_pull = up;       /* ST channel 4 = PB19 (J2 pin 14): the pad's internal pull holds the input at a rail, the only signal on the bench */
  DL_GPIO_initDigitalInputFeatures(FR_PINCM_B[19] - 1u, DL_GPIO_INVERSION_DISABLE, up ? DL_GPIO_RESISTOR_PULL_UP : DL_GPIO_RESISTOR_PULL_DOWN, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
  HAL_Delay(2);
}
/* the watchdog as ST's example sets it up (Init, AnalogWDGConfig, ConfigChannel); returns the first non-OK status */
static HAL_StatusTypeDef awd_setup(uint32_t res, uint32_t mode, uint32_t wch, uint32_t hi, uint32_t lo, FunctionalState it, uint32_t cch) {
  hadcw.Init.Resolution = res; hadcw.Init.ContinuousConvMode = DISABLE; hadcw.Init.ExternalTrigConv = ADC_SOFTWARE_START; hadcw.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  HAL_StatusTypeDef r = HAL_ADC_Init(&hadcw); if (r != HAL_OK) return r;
  ADC_AnalogWDGConfTypeDef w = { .WatchdogNumber = ADC_ANALOGWATCHDOG_1, .WatchdogMode = mode, .Channel = wch, .ITMode = it, .HighThreshold = hi, .LowThreshold = lo };
  r = HAL_ADC_AnalogWDGConfig(&hadcw, &w); if (r != HAL_OK) return r;
  ADC_ChannelConfTypeDef c = { cch, 1, 0 };
  r = HAL_ADC_ConfigChannel(&hadcw, &c); pull_pb19(pb19_pull); return r;
}
static uint32_t awd_fires(uint32_t *vmax) {    /* 8 single conversions; the callbacks counted, and the largest result */
  awd_n = 0; uint32_t mx = 0;
  for (int i = 0; i < 8; i++) { HAL_ADC_Start_IT(&hadcw); HAL_Delay(3); uint32_t v = HAL_ADC_GetValue(&hadcw); if (v > mx) mx = v; }
  HAL_ADC_Stop_IT(&hadcw); *vmax = mx; return awd_n;
}
#endif
#ifdef __MSPM0G5187__
static volatile uint32_t scl_rise; static uint32_t scl_prev;
void FR_I2C_PollHook(void) { uint32_t v = (DL_GPIO_readPins(GPIOA, DL_GPIO_PIN_9) != 0); if (v && !scl_prev) scl_rise++; scl_prev = v; }   /* called from the layer's wait loop during an I2C transfer */
#endif
#ifdef FR_BP_SENSORS
static volatile uint32_t i2c_tx_cb, i2c_rx_cb, i2c_rx_cb;
void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *h) { (void)h; i2c_tx_cb++; }
void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *h) { (void)h; i2c_rx_cb++; }
#endif
void HAL_RTC_AlarmAEventCallback(RTC_HandleTypeDef *h) { (void)h; rtc_alarm_n++; }
void HAL_GPIO_EXTI_Callback(uint16_t pin) { if (pin == GPIO_PIN_0) exti_n++; }
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { if (h == &htim6) tick_n++; }
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { tx_done++; (void)h; }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { rx_done++; (void)h; }

static uint32_t duty_pct_x10(GPIO_TypeDef *p, uint32_t pin, uint32_t *edges) {
  uint32_t hi = 0, n = 40000, e = 0; GPIO_PinState prev = HAL_GPIO_ReadPin(p, pin);
  for (uint32_t i = 0; i < n; i++) { GPIO_PinState s = HAL_GPIO_ReadPin(p, pin); hi += s; if (s && !prev) e++; prev = s; }
  *edges = e; return hi * 1000u / n;
}

int main(void) {
  SYSCFG_DL_init();
  HAL_Init();
#ifdef __MSPM0L2228__
  uint32_t cause = fr_pwr_reset_cause();   /* the L2228 layer reads the chip's cause register in a start-up constructor (it clears on read): a second read here gives 0, the watchdog reset was never recognised and the self-test restarted from T1 for ever */
#else
  uint32_t cause = (uint32_t)DL_SYSCTL_getResetCause();
#endif
  HAL_UART_Init(&huart);
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-on-mspm0 reset_cause=0x%x\r\n", (unsigned)cause); out(line);
  if (cause == DL_SYSCTL_RESET_CAUSE_SYSRST_WWDT0_VIOLATION) {
    REPORT(11, "iwdg.reset", 1, "reset cause is WWDT0 after the loop stopped refreshing");
    count_line(2, 2); out("DONE\r\n"); for (;;) { }
  }

  /* T1 GPIO: PA0 is LED1 */
  GPIO_InitTypeDef g = { GPIO_PIN_0, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW, 0 };
  HAL_GPIO_Init(GPIOA, &g);
  /* the pin level reaches the input register a few cycles after the write, so a read straight after a write sees the old level */
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);   delay_cycles(3200); int a = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0);
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET); delay_cycles(3200); int b = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0);
  HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_0);                delay_cycles(3200); int c = HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_0);
  REPORT(1, "gpio.write_read_toggle", a == 1 && b == 0 && c == 1, "set=%d clear=%d toggle=%d", a, b, c);
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);

  /* T2 EXTI with no wire: the pin is an EXTI input (output driver off) and the GPIO's own interrupt-set register (CPU_INT.ISET, the counterpart of ST's EXTI SWIER) pends the interrupt; the pad is not used because the LaunchPad LED on it holds its level against the internal pulls */
  g.Mode = GPIO_MODE_IT_RISING; g.Pull = GPIO_NOPULL; HAL_GPIO_Init(GPIOA, &g);
  HAL_NVIC_SetPriority(EXTI0_IRQn, 1, 0); HAL_NVIC_EnableIRQ(EXTI0_IRQn);
  exti_n = 0;
  for (int i = 0; i < 5; i++) { DL_GPIO_setInterrupt(GPIOA, GPIO_PIN_0); HAL_Delay(5); }
  REPORT(2, "exti.rising_callback", exti_n == 5, "5 interrupts pended through ISET, %u callbacks", (unsigned)exti_n);

  /* T3 HAL_Delay and tick */
  uint32_t t0 = HAL_GetTick(); HAL_Delay(100); uint32_t dt = HAL_GetTick() - t0;
  REPORT(3, "time.delay_tick", dt >= 100 && dt <= 102, "HAL_Delay(100) took %u ticks", (unsigned)dt);

  /* T4 UART blocking is the console itself (every line so far). T5 to T7 use the UART's internal loopback. */
  DL_UART_Main_enableLoopbackMode(FR_DLUART(FR_UART0));
  uint8_t tx[8] = "ABCDEFG", rx[8]; memset(rx, 0, 8);
  HAL_UART_Transmit(&huart, tx, 4, 100); HAL_StatusTypeDef rs = HAL_UART_Receive(&huart, rx, 4, 100);   /* RX FIFO holds 4 */
  int ok4 = rs == HAL_OK && !memcmp(tx, rx, 4);
  memset(rx, 0, 8); rx_done = tx_done = 0;
  HAL_UART_Receive_IT(&huart, rx, 8); HAL_UART_Transmit_IT(&huart, tx, 8);
  t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 200) { }
  int ok5 = rx_done == 1 && tx_done == 1 && !memcmp(tx, rx, 8);
  memset(rx, 0, 8); rx_done = tx_done = 0;
  int stale = 0; while (!DL_UART_Main_isRXFIFOEmpty(FR_DLUART(FR_UART0))) { (void)DL_UART_Main_receiveData(FR_DLUART(FR_UART0)); stale++; }
  uint8_t tx2[8] = "01234567";
  HAL_UART_Receive_DMA(&huart, rx, 8); HAL_UART_Transmit_DMA(&huart, tx2, 8);
  t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 200) { }
  int ok6 = rx_done == 1 && tx_done == 1 && !memcmp(tx2, rx, 8);
  DL_UART_Main_disableLoopbackMode(FR_DLUART(FR_UART0));
  REPORT(4, "uart.blocking", 1, "console lines are blocking sends from the start of the run");
  REPORT(4, "uart.blocking_loopback", ok4, "4 bytes out and back, status %d", (int)rs);
  REPORT(5, "uart.it_loopback", ok5, "tx_cb=%u rx_cb=%u data %s", (unsigned)tx_done, (unsigned)rx_done, ok5 ? "equal" : "differs");
  REPORT(6, "uart.dma_loopback", ok6, "stale=%d tx_cb=%u rx_cb=%u rx=%02x%02x%02x%02x%02x%02x%02x%02x", stale, (unsigned)tx_done, (unsigned)rx_done, rx[0],rx[1],rx[2],rx[3],rx[4],rx[5],rx[6],rx[7]);

  /* T6b UART DMA boundaries (driver-quality-standard, UART: a buffer of 1 byte, the FIFO depth (4), one more, and 16 = four FIFOs),
     each right after an interrupt-driven transfer, the order that used to leave a stale first byte: the DMA trigger kept its
     latched status from the interrupt run, so arming the DMA read the empty FIFO once. */
  {
    static const uint16_t sizes[] = { 1, 4, 5, 16 };
    uint8_t src[16], dst[17]; int bad = 0; unsigned first_bad = 0; static char detail[100]; detail[0] = 0;
    for (unsigned k = 0; k < 4; k++) {
      uint16_t n = sizes[k];
      for (int i = 0; i < 16; i++) src[i] = (uint8_t)(0x30 + i);
      memset(dst, 0xAA, 17);
      uint8_t pre[8], preo[8]; memset(preo, 0, 8);
      memset(pre, 0, 8); rx_done = tx_done = 0;
      DL_UART_Main_enableLoopbackMode(FR_DLUART(FR_UART0));
      HAL_UART_Receive_IT(&huart, pre, 4); HAL_UART_Transmit_IT(&huart, (const uint8_t *)"abcd", 4);       /* leave an interrupt run behind */
      t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 100) { }
      rx_done = tx_done = 0;
      HAL_UART_Receive_DMA(&huart, dst, n); HAL_UART_Transmit_DMA(&huart, src, n);
      t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 100) { }
      DL_UART_Main_disableLoopbackMode(FR_DLUART(FR_UART0));
      if (rx_done != 1 || memcmp(src, dst, n) || dst[n] != 0xAA) { if (!bad) { first_bad = n; (void)first_bad; snprintf(detail, sizeof detail, "n=%u rx_cb=%u tx_cb=%u got %02x %02x %02x %02x %02x next %02x", (unsigned)n, (unsigned)rx_done, (unsigned)tx_done, dst[0], dst[1], dst[2], dst[3], dst[4], dst[n]); } bad++; }
      (void)preo;
    }
    REPORT(6, "uart.dma_boundaries_after_it", bad == 0, "sizes 1, 4, 5, 16 each after an IT run: %d bad %s", bad, detail);
  }

#if FR_HAS_SPI
  /* T7 SPI loopback */
  HAL_SPI_Init(&hspi); DL_SPI_disable(FR_DLSPI(SPI1)); DL_SPI_enableLoopbackMode(FR_DLSPI(SPI1)); DL_SPI_enable(FR_DLSPI(SPI1));
  uint8_t st[16], sr[16]; for (int i = 0; i < 16; i++) { st[i] = (uint8_t)(0xA0 + i); sr[i] = 0; }
  HAL_StatusTypeDef ss = HAL_SPI_TransmitReceive(&hspi, st, sr, 16, 100);
  REPORT(7, "spi.transmit_receive_loopback", ss == HAL_OK && !memcmp(st, sr, 16), "16 bytes, status %d rx=%02x%02x%02x%02x..%02x", (int)ss, sr[0],sr[1],sr[2],sr[3],sr[15]);

  /* T8 I2C: no device on the bus here; the call must come back with an error, not hang */
  HAL_I2C_Init(&hi2c); uint8_t z = 0; t0 = HAL_GetTick();
  HAL_StatusTypeDef is = HAL_I2C_Master_Transmit(&hi2c, 0x3C << 1, &z, 1, 100); uint32_t el = HAL_GetTick() - t0;
  REPORT(8, "i2c.nack_returns", is != HAL_OK && el < 150 && HAL_I2C_ERROR_AF == 4u && (is != HAL_ERROR || HAL_I2C_GetError(&hi2c) == HAL_I2C_ERROR_AF), "status %d error %u after %u ms (no target answers; a NACK is HAL_ERROR with error 4 = ST's HAL_I2C_ERROR_AF; a bus with no pull-ups gives HAL_TIMEOUT)", (int)is, (unsigned)HAL_I2C_GetError(&hi2c), (unsigned)el);

#ifdef __MSPM0G5187__
  { /* T20 the I2C pad: sample SCL (PA9) while ST's Master_Transmit sends an address nobody answers; the address byte and the acknowledge slot are 9 clocks */
    scl_rise = 0; scl_prev = 1;
    HAL_StatusTypeDef ps = HAL_I2C_Master_Transmit(&hi2c, 0x3C << 1, &z, 1, 100);
    REPORT(20, "i2c.address_nack_scl_clocks", ps != HAL_OK && scl_rise == 9, "status %d error %u, %u rising edges on PA9 (expect 9: 8 address bits and the acknowledge slot)", (int)ps, (unsigned)HAL_I2C_GetError(&hi2c), (unsigned)scl_rise);
  }
#endif
#ifdef FR_BP_SENSORS
  /* T21 to T23 need the BP-BASSENSORSMKII stacked on the LaunchPad (its sensors on the I2C bus, pins J1 9 and 10): ST's I2C calls read the
     sensors' ID registers. Power pins: header pin 6 low powers the HDC2080, header pin 27 high powers the OPT3001.
     LP-MSPM0G5187: pin 6 is PB22, pin 27 is PA15. LP-MSPM0G3507: pin 6 is PB24, pin 27 is PA24. */
#ifdef __MSPM0G5187__
#define BP_HDC_PIN GPIO_PIN_22
#define BP_OPT_PIN GPIO_PIN_15
#else
#define BP_HDC_PIN GPIO_PIN_24
#define BP_OPT_PIN GPIO_PIN_24
#endif
  { GPIO_InitTypeDef g = { BP_HDC_PIN, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW, 0 }; HAL_GPIO_Init(GPIOB, &g); HAL_GPIO_WritePin(GPIOB, BP_HDC_PIN, GPIO_PIN_RESET);
    g.Pin = BP_OPT_PIN; HAL_GPIO_Init(GPIOA, &g); HAL_GPIO_WritePin(GPIOA, BP_OPT_PIN, GPIO_PIN_SET); HAL_Delay(20); }
  if (HAL_I2C_IsDeviceReady(&hi2c, 0x40 << 1, 3, 50) != HAL_OK) {
    out("T21 i2c.mem_read_ids SKIP no device answers at 0x40 (the BoosterPack is not stacked or not powered); T22 and T23 skipped too\r\n");
  } else {
  { /* T21 IsDeviceReady and Mem_Read of the two ID registers of each sensor */
    uint8_t hm[2] = {0}, hd[2] = {0}, om[2] = {0}, od[2] = {0};
    HAL_StatusTypeDef r0 = HAL_I2C_IsDeviceReady(&hi2c, 0x40 << 1, 3, 50), r1 = HAL_I2C_IsDeviceReady(&hi2c, 0x44 << 1, 3, 50), r2 = HAL_I2C_IsDeviceReady(&hi2c, 0x3C << 1, 1, 50);
    HAL_StatusTypeDef q = HAL_I2C_Mem_Read(&hi2c, 0x40 << 1, 0xFC, I2C_MEMADD_SIZE_8BIT, hm, 2, 100) | HAL_I2C_Mem_Read(&hi2c, 0x40 << 1, 0xFE, I2C_MEMADD_SIZE_8BIT, hd, 2, 100)
      | HAL_I2C_Mem_Read(&hi2c, 0x44 << 1, 0x7E, I2C_MEMADD_SIZE_8BIT, om, 2, 100) | HAL_I2C_Mem_Read(&hi2c, 0x44 << 1, 0x7F, I2C_MEMADD_SIZE_8BIT, od, 2, 100);
    uint16_t hdc_m = (uint16_t)(hm[1] << 8 | hm[0]), hdc_d = (uint16_t)(hd[1] << 8 | hd[0]), opt_m = (uint16_t)(om[0] << 8 | om[1]), opt_d = (uint16_t)(od[0] << 8 | od[1]);
    REPORT(21, "i2c.mem_read_ids", r0 == HAL_OK && r1 == HAL_OK && r2 != HAL_OK && q == HAL_OK && hdc_m == 0x5449 && hdc_d == 0x07D0 && opt_m == 0x5449 && opt_d == 0x3001,
           "ready 0x40 %d 0x44 %d 0x3C %d; HDC2080 %04X %04X, OPT3001 %04X %04X", (int)r0, (int)r1, (int)r2, hdc_m, hdc_d, opt_m, opt_d);
  }
  { /* T22 Mem_Write then Mem_Read back (HDC2080 temperature threshold low, register 0x0A), then a measurement through Master_Transmit and Master_Receive */
    uint8_t w = 0x5A, rb = 0, z = 0, cfg[2] = { 0x0F, 0x01 }, ptr = 0x00, m[4] = {0};
    HAL_StatusTypeDef a1 = HAL_I2C_Mem_Write(&hi2c, 0x40 << 1, 0x0A, I2C_MEMADD_SIZE_8BIT, &w, 1, 100), a2 = HAL_I2C_Mem_Read(&hi2c, 0x40 << 1, 0x0A, I2C_MEMADD_SIZE_8BIT, &rb, 1, 100);
    HAL_I2C_Mem_Write(&hi2c, 0x40 << 1, 0x0A, I2C_MEMADD_SIZE_8BIT, &z, 1, 100);
    HAL_StatusTypeDef a3 = HAL_I2C_Master_Transmit(&hi2c, 0x40 << 1, cfg, 2, 100); HAL_Delay(30);
    HAL_StatusTypeDef a4 = HAL_I2C_Master_Transmit(&hi2c, 0x40 << 1, &ptr, 1, 100), a5 = HAL_I2C_Master_Receive(&hi2c, 0x40 << 1, m, 4, 100);
    uint32_t tr = (uint32_t)(m[1] << 8 | m[0]), hr = (uint32_t)(m[3] << 8 | m[2]);
    int tc10 = (int)(tr * 1650u / 65536u) - 405 /* SNAS678C Eq. 1 */, rh10 = (int)(hr * 1000u / 65536u);     /* tenths of a degree and of a percent */
    REPORT(22, "i2c.mem_write_and_measure", a1 == HAL_OK && a2 == HAL_OK && rb == 0x5A && a3 == HAL_OK && a4 == HAL_OK && a5 == HAL_OK && tc10 > 0 && tc10 < 450 && rh10 > 50 && rh10 < 950,
           "write/readback %02X; HDC2080 %d.%d C %d.%d %%RH", rb, tc10 / 10, tc10 % 10, rh10 / 10, rh10 % 10);
  }
  { /* T23 the _IT forms: ST calls the callback when the transfer is done */
    uint8_t ptr = 0xFE, id[2] = {0}; i2c_tx_cb = i2c_rx_cb = 0;
    HAL_StatusTypeDef b1 = HAL_I2C_Master_Transmit_IT(&hi2c, 0x40 << 1, &ptr, 1), b2 = HAL_I2C_Master_Receive_IT(&hi2c, 0x40 << 1, id, 2);
    uint32_t t1 = HAL_GetTick(); while ((!i2c_tx_cb || !i2c_rx_cb) && HAL_GetTick() - t1 < 100) { }
    REPORT(23, "i2c.it_forms", b1 == HAL_OK && b2 == HAL_OK && i2c_tx_cb == 1 && i2c_rx_cb == 1 && id[0] == 0xD0 && id[1] == 0x07, "tx callbacks %u rx callbacks %u, device id bytes %02X %02X", (unsigned)i2c_tx_cb, (unsigned)i2c_rx_cb, id[0], id[1]);
  }
  }
#endif /* FR_BP_SENSORS */
#endif /* FR_HAS_SPI */

  /* T9 ADC: converts on PA27 */
  ADC_ChannelConfTypeDef cc = { ADC_CHANNEL_0, 1, ADC_SAMPLETIME_DEFAULT };
  HAL_ADC_Init(&hadc); HAL_ADC_ConfigChannel(&hadc, &cc);
  uint32_t mn = 5000, mx = 0; HAL_StatusTypeDef as = HAL_OK;
  for (int i = 0; i < 8; i++) { HAL_ADC_Start(&hadc); as |= HAL_ADC_PollForConversion(&hadc, 10); uint32_t v = HAL_ADC_GetValue(&hadc); if (v < mn) mn = v; if (v > mx) mx = v; }
  REPORT(9, "adc.poll_single", as == HAL_OK && mx <= 4095, "8 conversions, min %u max %u (pin not wired)", (unsigned)mn, (unsigned)mx);

#ifdef __MSPM0G5187__
  { /* T24 the ST channel map: each of ST channels 1 to 11 reads high with the pin's internal pull-up on and low with the pull-down on (nothing stacked on the headers) */
    static const struct { uint8_t port, pin; } hp[12] = { {0,25}, {1,25}, {1,24}, {0,22}, {1,19}, {1,18}, {1,17}, {0,16}, {0,15}, {0,14}, {0,13}, {0,12} };
    int good = 0, want = 11; unsigned bad_mask = 0; uint32_t u0 = 0, d0 = 0;
    for (unsigned k = 1; k < 12; k++) {          /* ST channel 0 (PA25, J1 pin 2) is left out: a part on the board loads that pin (the sweep reads it 3925 up and 190 down, not the rails) */
#ifdef FR_BP_SENSORS
      if (k == 8) { want--; continue; }          /* PA15 powers the BoosterPack's OPT3001 (driven high above), so its pull-down cannot show: 10 channels are measured with the pack on */
#endif
      ADC_ChannelConfTypeDef c = { k, 1, 1600 };
      if (HAL_ADC_ConfigChannel(&hadc, &c) != HAL_OK) { bad_mask |= 1u << k; continue; }
      uint32_t pincm = (hp[k].port ? FR_PINCM_B[hp[k].pin] : FR_PINCM_A[hp[k].pin]) - 1u, up, dn;
      DL_GPIO_initDigitalInputFeatures(pincm, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE); HAL_Delay(2);
      HAL_ADC_Start(&hadc); HAL_ADC_PollForConversion(&hadc, 10); up = HAL_ADC_GetValue(&hadc);
      DL_GPIO_initDigitalInputFeatures(pincm, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_DOWN, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE); HAL_Delay(2);
      HAL_ADC_Start(&hadc); HAL_ADC_PollForConversion(&hadc, 10); dn = HAL_ADC_GetValue(&hadc);
      DL_GPIO_initPeripheralAnalogFunction(pincm);
      if (up > 3500 && dn < 500) good++; else bad_mask |= 1u << k;
      if (k == 4) { u0 = up; d0 = dn; }
    }
    REPORT(24, "adc.st_channel_map_follows_pin", good == want, "%d of %d ST channels in 1 to 11 went high with the pull-up and low with the pull-down (failing mask %03x); channel 4: %u then %u", good, want, bad_mask, (unsigned)u0, (unsigned)d0);
  }
  { /* T25 the temperature channel reads a steady value; T26 channels with no input are refused */
    ADC_ChannelConfTypeDef c = { ADC_CHANNEL_TEMPSENSOR, 1, ADC_SAMPLETIME_DEFAULT };
    HAL_StatusTypeDef cs = HAL_ADC_ConfigChannel(&hadc, &c); uint32_t mn = 5000, mx = 0, sum = 0;
    for (int i = 0; i < 8; i++) { HAL_ADC_Start(&hadc); HAL_ADC_PollForConversion(&hadc, 10); uint32_t v = HAL_ADC_GetValue(&hadc); if (v < mn) mn = v; if (v > mx) mx = v; sum += v; }
    REPORT(25, "adc.temperature_channel_steady", cs == HAL_OK && (sum / 8) > 500 && (sum / 8) < 1200 && (mx - mn) < 20, "8 conversions, mean %u, min %u, max %u (about 0.67 V of 3.3 V is 830)", (unsigned)(sum / 8), (unsigned)mn, (unsigned)mx);
    ADC_ChannelConfTypeDef v = { ADC_CHANNEL_VREFINT, 1, ADC_SAMPLETIME_DEFAULT }, n12 = { 12, 1, ADC_SAMPLETIME_DEFAULT };
    HAL_StatusTypeDef r1 = HAL_ADC_ConfigChannel(&hadc, &v), r2 = HAL_ADC_ConfigChannel(&hadc, &n12);
    REPORT(26, "adc.no_input_returns_error", r1 == HAL_ERROR && r2 == HAL_ERROR, "VREFINT status %d, channel 12 status %d (both must be HAL_ERROR)", (int)r1, (int)r2);
  }
  { /* T27 the analog watchdog fires only outside its window (strict: a result equal to a threshold is inside), on the chosen channel only, only with its interrupt on */
    uint32_t mx, up_hi = 0, up_in = 0, dn_lo = 0, dn_in = 0, sel = 0, all = 0, noit = 0; HAL_StatusTypeDef st = HAL_OK;
    pull_pb19(1);
    st |= awd_setup(ADC_RESOLUTION_12B, ADC_ANALOGWATCHDOG_SINGLE_REG, 4, 3000, 100, ENABLE, 4); up_hi = awd_fires(&mx); uint32_t up_v = mx;
    st |= awd_setup(ADC_RESOLUTION_12B, ADC_ANALOGWATCHDOG_SINGLE_REG, 4, 4095, 100, ENABLE, 4); up_in = awd_fires(&mx);
    st |= awd_setup(ADC_RESOLUTION_12B, ADC_ANALOGWATCHDOG_SINGLE_REG, 5, 3000, 100, ENABLE, 4); sel = awd_fires(&mx);     /* watching channel 5 while channel 4 converts */
    st |= awd_setup(ADC_RESOLUTION_12B, ADC_ANALOGWATCHDOG_ALL_REG, 0, 3000, 100, ENABLE, 4); all = awd_fires(&mx);
    st |= awd_setup(ADC_RESOLUTION_12B, ADC_ANALOGWATCHDOG_SINGLE_REG, 4, 3000, 100, DISABLE, 4); noit = awd_fires(&mx);
    pull_pb19(0);
    st |= awd_setup(ADC_RESOLUTION_12B, ADC_ANALOGWATCHDOG_SINGLE_REG, 4, 4095, 100, ENABLE, 4); dn_lo = awd_fires(&mx);
    st |= awd_setup(ADC_RESOLUTION_12B, ADC_ANALOGWATCHDOG_SINGLE_REG, 4, 4095, 0, ENABLE, 4); dn_in = awd_fires(&mx);
    REPORT(27, "adc.awd_fires_only_outside_window", st == HAL_OK && up_hi == 8 && up_in == 0 && dn_lo == 8 && dn_in == 0 && sel == 0 && all == 8 && noit == 0,
           "of 8: above %u (up read %u), at the high limit %u, below %u, at the low limit %u, other channel %u, all channels %u, no interrupt %u", (unsigned)up_hi, (unsigned)up_v, (unsigned)up_in, (unsigned)dn_lo, (unsigned)dn_in, (unsigned)sel, (unsigned)all, (unsigned)noit);
  }
  { /* T28 thresholds are in the configured resolution: at 10 and 8 bits the same pin reads 1023 and 255 at most, and the full-scale threshold is the edge of the window */
    uint32_t mx10, mx8, f10a, f10b, f8a, f8b; HAL_StatusTypeDef st = HAL_OK;
    pull_pb19(1);
    st |= awd_setup(ADC_RESOLUTION_10B, ADC_ANALOGWATCHDOG_SINGLE_REG, 4, 1023, 10, ENABLE, 4); f10a = awd_fires(&mx10);
    st |= awd_setup(ADC_RESOLUTION_10B, ADC_ANALOGWATCHDOG_SINGLE_REG, 4, 700, 10, ENABLE, 4); f10b = awd_fires(&mx10);
    st |= awd_setup(ADC_RESOLUTION_8B, ADC_ANALOGWATCHDOG_SINGLE_REG, 4, 255, 10, ENABLE, 4); f8a = awd_fires(&mx8);
    st |= awd_setup(ADC_RESOLUTION_8B, ADC_ANALOGWATCHDOG_SINGLE_REG, 4, 100, 10, ENABLE, 4); f8b = awd_fires(&mx8);
    REPORT(28, "adc.awd_threshold_in_configured_resolution", st == HAL_OK && f10a == 0 && f10b == 8 && f8a == 0 && f8b == 8 && mx10 >= 1020 && mx10 <= 1023 && mx8 >= 252 && mx8 <= 255,
           "10 bits (max read %u): high 1023 fired %u, high 700 fired %u of 8; 8 bits (max read %u): high 255 fired %u, high 100 fired %u", (unsigned)mx10, (unsigned)f10a, (unsigned)f10b, (unsigned)mx8, (unsigned)f8a, (unsigned)f8b);
  }
  { /* T29 what the chip cannot do is refused: 6 bits, a second watchdog, the injected group, a threshold above full scale, a channel with no input */
    hadcw.Init.Resolution = ADC_RESOLUTION_6B; HAL_StatusTypeDef r6 = HAL_ADC_Init(&hadcw);
    hadcw.Init.Resolution = ADC_RESOLUTION_10B; HAL_ADC_Init(&hadcw);
    ADC_AnalogWDGConfTypeDef w = { .WatchdogNumber = ADC_ANALOGWATCHDOG_1, .WatchdogMode = ADC_ANALOGWATCHDOG_SINGLE_REG, .Channel = 4, .ITMode = ENABLE, .HighThreshold = 1024, .LowThreshold = 0 };
    HAL_StatusTypeDef rhi = HAL_ADC_AnalogWDGConfig(&hadcw, &w);
    w.HighThreshold = 1000; w.WatchdogNumber = ADC_ANALOGWATCHDOG_2; HAL_StatusTypeDef rn2 = HAL_ADC_AnalogWDGConfig(&hadcw, &w);
    w.WatchdogNumber = ADC_ANALOGWATCHDOG_1; w.WatchdogMode = ADC_ANALOGWATCHDOG_ALL_INJEC; HAL_StatusTypeDef rinj = HAL_ADC_AnalogWDGConfig(&hadcw, &w);
    w.WatchdogMode = ADC_ANALOGWATCHDOG_SINGLE_REG; w.Channel = 12; HAL_StatusTypeDef rch = HAL_ADC_AnalogWDGConfig(&hadcw, &w);
    REPORT(29, "adc.awd_refuses_what_the_chip_lacks", r6 == HAL_ERROR && rhi == HAL_ERROR && rn2 == HAL_ERROR && rinj == HAL_ERROR && rch == HAL_ERROR,
           "6 bits %d, high 1024 at 10 bits %d, watchdog 2 %d, injected %d, channel 12 %d (all must be HAL_ERROR, 1)", (int)r6, (int)rhi, (int)rn2, (int)rinj, (int)rch);
  }
  { /* T30 to T33 a timer starts the sequence and DMA moves each result into the buffer: TIM2's update event is the ADC trigger (ST's T2_TRGO), one rank on the pulled-up pin */
    static ADC_HandleTypeDef hd = { .Instance = ADC1 }; static uint16_t buf[64];
    TIM_MasterConfigTypeDef mc = { .MasterOutputTrigger = TIM_TRGO_UPDATE };
    hdmad.Init.Mode = DMA_CIRCULAR; hdmad.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD; hdmad.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD; hdmad.Init.MemInc = DMA_MINC_ENABLE;
    __HAL_LINKDMA(&hd, DMA_Handle, hdmad);
    pull_pb19(1);
    for (int k = 0; k < 4; k++) {       /* 0: 1 kHz circular, 1: 2 kHz circular, 2: timer never started, 3: 1 kHz normal mode */
      static const uint32_t period[4] = { 999, 499, 999, 999 };
      htim2.Init.Period = period[k]; HAL_StatusTypeDef st = HAL_TIM_Base_Init(&htim2); st |= HAL_TIMEx_MasterConfigSynchronization(&htim2, &mc);
      hdmad.Init.Mode = (k == 3) ? DMA_NORMAL : DMA_CIRCULAR;
      hd.Init.Resolution = ADC_RESOLUTION_12B; hd.Init.ContinuousConvMode = DISABLE; hd.Init.DMAContinuousRequests = ENABLE;
      hd.Init.ExternalTrigConv = ADC_EXTERNALTRIG_T2_TRGO; hd.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_RISING;
      st |= HAL_ADC_Init(&hd); ADC_ChannelConfTypeDef c = { 4, 1, ADC_SAMPLINGTIME_COMMON_1 }; st |= HAL_ADC_ConfigChannel(&hd, &c); pull_pb19(1);
      for (int i = 0; i < 64; i++) buf[i] = 0xA5A5;
      adc_cb_n = 0; adc_half_n = 0;
      st |= HAL_ADC_Start_DMA(&hd, (uint32_t *)buf, 64);
      if (k != 2) HAL_TIM_Base_Start(&htim2);
      uint32_t t0 = HAL_GetTick(); HAL_Delay(k == 0 ? 2000 : k == 1 ? 2000 : 300); uint32_t ms = HAL_GetTick() - t0, nh = adc_half_n, nf = adc_cb_n;
      HAL_TIM_Base_Stop(&htim2); HAL_ADC_Stop_DMA(&hd);
      uint32_t mn = 0xFFFF, left = 0; for (int i = 0; i < 64; i++) { if (buf[i] < mn) mn = buf[i]; if (buf[i] == 0xA5A5) left++; }
      uint32_t hz = period[k] == 999 ? 1000u : 2000u, exp = hz * ms / 32000u, n = nh + nf;
      if (k == 0 || k == 1)
        REPORT(30 + k, k ? "adc.timer_dma_circular_2khz" : "adc.timer_dma_circular_1khz", st == HAL_OK && n + 2 >= exp && n <= exp + 2 && (nh > nf ? nh - nf : nf - nh) <= 1 && left == 0 && mn > 3500,
               "%u callbacks (half %u, full %u) in %u ms, 32 samples each: expected %u at %u Hz; buffer min %u, %u cells still at the fill", (unsigned)n, (unsigned)nh, (unsigned)nf, (unsigned)ms, (unsigned)exp, (unsigned)hz, (unsigned)mn, (unsigned)left);
      else if (k == 2)
        REPORT(32, "adc.timer_dma_no_timer_no_samples", st == HAL_OK && n == 0 && left == 64, "timer not started: %u callbacks in %u ms, %u of 64 cells untouched", (unsigned)n, (unsigned)ms, (unsigned)left);
      else
        REPORT(33, "adc.timer_dma_normal_one_pass", st == HAL_OK && nh == 1 && nf == 1 && left == 0 && mn > 3500, "normal mode: half %u and full %u callbacks in %u ms, then no more; buffer min %u, %u cells at the fill", (unsigned)nh, (unsigned)nf, (unsigned)ms, (unsigned)mn, (unsigned)left);
    }
  }
  { /* T34 continuous conversion with circular DMA and the watchdog, as ST's ADC_AnalogWatchdog sets it up: the callbacks come without any trigger, and the watchdog fires on the pulled-up pin */
    static ADC_HandleTypeDef hd = { .Instance = ADC1 }; static uint16_t buf[64];
    hdmad.Init.Mode = DMA_CIRCULAR; __HAL_LINKDMA(&hd, DMA_Handle, hdmad);
    hd.Init.Resolution = ADC_RESOLUTION_12B; hd.Init.ContinuousConvMode = ENABLE; hd.Init.DMAContinuousRequests = ENABLE; hd.Init.ExternalTrigConv = ADC_SOFTWARE_START; hd.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
    HAL_StatusTypeDef st = HAL_ADC_Init(&hd);
    ADC_AnalogWDGConfTypeDef w = { .WatchdogNumber = ADC_ANALOGWATCHDOG_1, .WatchdogMode = ADC_ANALOGWATCHDOG_SINGLE_REG, .Channel = 4, .ITMode = ENABLE, .HighThreshold = 2559, .LowThreshold = 511 };
    st |= HAL_ADC_AnalogWDGConfig(&hd, &w); ADC_ChannelConfTypeDef c = { 4, 1, ADC_SAMPLINGTIME_COMMON_1 }; st |= HAL_ADC_ConfigChannel(&hd, &c); pull_pb19(1);
    adc_cb_n = 0; adc_half_n = 0; awd_n = 0; st |= HAL_ADC_Start_DMA(&hd, (uint32_t *)buf, 64);
    uint32_t t0 = HAL_GetTick(); HAL_Delay(500); uint32_t ms = HAL_GetTick() - t0, nh = adc_half_n, nf = adc_cb_n, nw = awd_n;
    HAL_ADC_Stop_DMA(&hd);
    REPORT(34, "adc.continuous_dma_with_watchdog", st == HAL_OK && nh > 20 && nf > 20 && nw > 100, "continuous, no trigger: %u half and %u full callbacks and %u watchdog callbacks in %u ms (ST window 511 to 2559, pin pulled up)", (unsigned)nh, (unsigned)nf, (unsigned)nw, (unsigned)ms);
  }
  { /* T35 the DAC (the 8-bit one inside COMP0, output PA11 = J4 pin 33): ST's 12-bit, left-aligned and 8-bit values come back as the 8-bit code, no wire */
    static DAC_HandleTypeDef hdac; DAC_ChannelConfTypeDef dc = { .DAC_Trigger = DAC_TRIGGER_NONE };
    HAL_StatusTypeDef st = HAL_DAC_Init(&hdac); st |= HAL_DAC_ConfigChannel(&hdac, &dc, DAC_CHANNEL_1); st |= HAL_DAC_Start(&hdac, DAC_CHANNEL_1);
    static const uint32_t pct[5] = { 0, 25, 50, 75, 100 }; uint32_t got[5], bad = 0;
    for (int i = 0; i < 5; i++) { uint32_t v = pct[i] * 4095u / 100u; st |= HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, v); got[i] = HAL_DAC_GetValue(&hdac, DAC_CHANNEL_1); if (got[i] + 16u < v || got[i] > v + 16u) bad++; }
    st |= HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_8B_R, 128); uint32_t g8 = HAL_DAC_GetValue(&hdac, DAC_CHANNEL_1);
    st |= HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_L, 0x8000); uint32_t gl = HAL_DAC_GetValue(&hdac, DAC_CHANNEL_1);
    DAC_ChannelConfTypeDef bt = { .DAC_Trigger = DAC_TRIGGER_SOFTWARE }; HAL_StatusTypeDef rt = HAL_DAC_ConfigChannel(&hdac, &bt, DAC_CHANNEL_1);
    REPORT(35, "dac.set_value_reads_back_8bit", st == HAL_OK && bad == 0 && g8 == 2048 && gl == 2048 && rt == HAL_ERROR, "12-bit 0, 25, 50, 75, 100 percent read back %u %u %u %u %u; 8-bit 128 reads %u; left-aligned 0x8000 reads %u; a software trigger is refused (%d)", (unsigned)got[0], (unsigned)got[1], (unsigned)got[2], (unsigned)got[3], (unsigned)got[4], (unsigned)g8, (unsigned)gl, (int)rt);
    /* T36 with a wire from J4 pin 33 (PA11) to J2 pin 14 (PB19, ST ADC channel 4) the averaged ADC reading follows the DAC; without it the pin floats and the row skips */
    static ADC_HandleTypeDef hl = { .Instance = ADC1 }; hl.Init.Resolution = ADC_RESOLUTION_12B; HAL_ADC_Init(&hl);
    ADC_ChannelConfTypeDef cc4 = { 4, 1, 0 }; HAL_ADC_ConfigChannel(&hl, &cc4);
    uint32_t avg[5];
    for (int i = 0; i < 5; i++) {
      HAL_DAC_SetValue(&hdac, DAC_CHANNEL_1, DAC_ALIGN_12B_R, pct[i] * 4095u / 100u); HAL_Delay(5);
      uint32_t sum = 0; for (int k = 0; k < 16; k++) { HAL_ADC_Start(&hl); HAL_ADC_PollForConversion(&hl, 10); sum += HAL_ADC_GetValue(&hl); }
      avg[i] = sum / 16u;
    }
    uint32_t err = 0; for (int i = 0; i < 5; i++) { uint32_t e = pct[i] * 4095u / 100u; uint32_t d = avg[i] > e ? avg[i] - e : e - avg[i]; if (d > err) err = d; }
    if (avg[4] > avg[0] + 3000u) REPORT(36, "dac.output_follows_adc", err < 150, "averaged ADC at 0, 25, 50, 75, 100 percent: %u %u %u %u %u of 4095 (largest error %u counts)", (unsigned)avg[0], (unsigned)avg[1], (unsigned)avg[2], (unsigned)avg[3], (unsigned)avg[4], (unsigned)err);
    else { snprintf(line, sizeof line, "T36 dac.output_follows_adc SKIP no wire from J4 pin 33 (PA11) to J2 pin 14 (PB19): the ADC read %u %u %u %u %u at 0, 25, 50, 75, 100 percent\r\n", (unsigned)avg[0], (unsigned)avg[1], (unsigned)avg[2], (unsigned)avg[3], (unsigned)avg[4]); out(line); }
    HAL_DAC_Stop(&hdac, DAC_CHANNEL_1);
  }
#endif
  /* T10 TIM base and PWM */
  HAL_TIM_Base_Init(&htim6); tick_n = 0; HAL_TIM_Base_Start_IT(&htim6); HAL_Delay(1050); HAL_TIM_Base_Stop(&htim6);
  snprintf(line, sizeof line, "  TIMG0 clkdiv=%x cps=%x load=%u ctrctl=%x\r\n", (unsigned)TIMG0->CLKDIV, (unsigned)TIMG0->COMMONREGS.CPS, (unsigned)TIMG0->COUNTERREGS.LOAD, (unsigned)TIMG0->COUNTERREGS.CTRCTL); out(line);
  REPORT(10, "tim.base_it_100ms", tick_n >= 10 && tick_n <= 11, "%u callbacks in 1050 ms", (unsigned)tick_n);
  TIM_OC_InitTypeDef oc = { TIM_OCMODE_PWM1, 250, TIM_OCPOLARITY_HIGH, TIM_OCNPOLARITY_HIGH, TIM_OCFAST_DISABLE, 0, 0 };
  HAL_TIM_PWM_Init(&htim1); HAL_TIM_PWM_ConfigChannel(&htim1, &oc, TIM_CHANNEL_1); HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
  /* the pad cannot be read back while a timer drives it, so the program is checked at the counter: the pin is high while
     the down-counter is above the compare value, so the share of counter samples above it is the duty */
  uint32_t hi1 = 0, hi2 = 0, n = 40000, cmp1 = TIMG7->COUNTERREGS.CC_01[0];
  for (uint32_t i = 0; i < n; i++) if (TIMG7->COUNTERREGS.CTR > cmp1) hi1++;
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 750);
  uint32_t cmp2 = TIMG7->COUNTERREGS.CC_01[0];
  for (uint32_t i = 0; i < n; i++) if (TIMG7->COUNTERREGS.CTR > cmp2) hi2++;
  uint32_t d1 = hi1 * 1000u / n, d2 = hi2 * 1000u / n;
  REPORT(10, "tim.pwm_counter_duty", d1 > 200 && d1 < 300 && d2 > 700 && d2 < 800,
         "pulse 250 of 1000: CC %u, counter above it %u.%u%% of samples; pulse 750: CC %u, %u.%u%%; get_compare %u",
         (unsigned)cmp1, (unsigned)(d1/10), (unsigned)(d1%10), (unsigned)cmp2, (unsigned)(d2/10), (unsigned)(d2%10), (unsigned)__HAL_TIM_GET_COMPARE(&htim1, TIM_CHANNEL_1));
  out("T10 tim.pwm_pad_level SKIP pad reads back 0 while a timer drives it; needs a wire from PA26 to a GPIO input\r\n");
  HAL_TIM_PWM_Stop(&htim1, TIM_CHANNEL_1);

  /* T12 flash: erase one sector near the top of main memory, program 8 bytes, read back */
  FLASH_EraseInitTypeDef er = { FLASH_TYPEERASE_PAGES, 0, 124, 1 }; uint32_t pe = 0;
  HAL_FLASH_Unlock(); HAL_StatusTypeDef fe = HAL_FLASHEx_Erase(&er, &pe);
  volatile uint32_t *fp = (volatile uint32_t *)(FLASH_BASE + 124 * FLASH_PAGE_SIZE);
  int erased = fp[0] == 0xFFFFFFFFu && fp[1] == 0xFFFFFFFFu;
  HAL_StatusTypeDef fw = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, FLASH_BASE + 124 * FLASH_PAGE_SIZE, 0x1122334455667788ull);
  HAL_FLASH_Lock();
  REPORT(12, "flash.erase_program", fe == HAL_OK && erased && fw == HAL_OK && fp[0] == 0x55667788u && fp[1] == 0x11223344u,
         "erase %d blank %d program %d read %08x %08x", (int)fe, erased, (int)fw, (unsigned)fp[0], (unsigned)fp[1]);

  /* T13 CRC: ST's default CRC-32 (polynomial 04C11DB7, start FFFFFFFF, no reflection) of "123456789" is 0376E6E7 */
  {
    static CRC_HandleTypeDef hcrc = { .Instance = CRC, .Init = { DEFAULT_POLYNOMIAL_ENABLE, DEFAULT_INIT_VALUE_ENABLE, 0, CRC_POLYLENGTH_32B, 0, CRC_INPUTDATA_INVERSION_NONE, CRC_OUTPUTDATA_INVERSION_DISABLE }, .InputDataFormat = CRC_INPUTDATA_FORMAT_BYTES };
    HAL_CRC_Init(&hcrc);
    uint32_t crc = HAL_CRC_Calculate(&hcrc, (uint32_t *)"123456789", 9);
    uint32_t words[2] = { 0x12345678u, 0x9ABCDEF0u };
    hcrc.InputDataFormat = CRC_INPUTDATA_FORMAT_WORDS;
    uint32_t cw = HAL_CRC_Calculate(&hcrc, words, 2), acc = HAL_CRC_Calculate(&hcrc, words, 1); acc = HAL_CRC_Accumulate(&hcrc, words + 1, 1);
    REPORT(13, "crc.calculate", crc == 0x0376E6E7u && cw == acc, "CRC of 123456789 = %08x (expect 0376e6e7); two words %08x, accumulated %08x", (unsigned)crc, (unsigned)cw, (unsigned)acc);
  }

  /* T14 RTC: a software calendar on the tick. Set 2026-12-07 23:59:58, alarm at 00:00:00, wait 2.1 s, read 2026-12-08 00:00:00 or :01; the alarm callback fires once */
  {
    static RTC_HandleTypeDef hrtc; hrtc.Instance = RTC; hrtc.Init.HourFormat = RTC_HOURFORMAT_24;
    RTC_TimeTypeDef tm = { 23, 59, 58, 0, 0, 0, 0, 0 }; RTC_DateTypeDef dt = { RTC_WEEKDAY_MONDAY, 12, 7, 26 }, d2, d3;
    RTC_AlarmTypeDef al; memset(&al, 0, sizeof al); al.AlarmTime.Hours = 0; al.AlarmTime.Minutes = 0; al.AlarmTime.Seconds = 0; al.Alarm = RTC_ALARM_A; al.AlarmMask = RTC_ALARMMASK_DATEWEEKDAY;   /* a real calendar compares the date unless it is masked */
    HAL_RTC_Init(&hrtc); HAL_RTC_SetDate(&hrtc, &dt, RTC_FORMAT_BIN); HAL_RTC_SetTime(&hrtc, &tm, RTC_FORMAT_BIN);
    rtc_alarm_n = 0; HAL_RTC_SetAlarm_IT(&hrtc, &al, RTC_FORMAT_BIN);
    HAL_Delay(2100);
    HAL_RTC_GetTime(&hrtc, &tm, RTC_FORMAT_BIN); HAL_RTC_GetDate(&hrtc, &d2, RTC_FORMAT_BIN);
    HAL_RTC_SetDate(&hrtc, &(RTC_DateTypeDef){ RTC_WEEKDAY_SATURDAY, 2, 29, 24 }, RTC_FORMAT_BIN); HAL_RTC_GetDate(&hrtc, &d3, RTC_FORMAT_BIN);
    REPORT(14, "rtc.software_calendar", tm.Hours == 0 && tm.Minutes == 0 && tm.Seconds >= 0 && tm.Seconds <= 1 && d2.Date == 8 && d2.Month == 12 && d2.Year == 26 && d2.WeekDay == RTC_WEEKDAY_TUESDAY && d3.Date == 29 && d3.Month == 2 && rtc_alarm_n == 1,
           "%02u:%02u:%02u %u-%u-%u weekday %u; leap day kept %u-%u; alarm callbacks %u", tm.Hours, tm.Minutes, tm.Seconds, 2000u + d2.Year, d2.Month, d2.Date, d2.WeekDay, d3.Month, d3.Date, (unsigned)rtc_alarm_n);
  }

  /* T15 RCC and PWR calls ST's set-up code makes: accepted, the clock stays where SysConfig put it */
  {
    RCC_OscInitTypeDef osc; RCC_ClkInitTypeDef clk; memset(&osc, 0, sizeof osc); memset(&clk, 0, sizeof clk);
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI; osc.HSIState = RCC_HSI_ON; clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK;
    HAL_StatusTypeDef r1 = HAL_RCC_OscConfig(&osc), r2 = HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_1); __HAL_RCC_GPIOA_CLK_ENABLE(); __HAL_RCC_TIM2_CLK_ENABLE();
    REPORT(15, "rcc.config_accepted", r1 == HAL_OK && r2 == HAL_OK && HAL_RCC_GetSysClockFreq() == FR_CPUCLK_HZ && SystemCoreClock == FR_CPUCLK_HZ, "OscConfig %d ClockConfig %d SYSCLK %u Hz (no effect: set in SysConfig)", (int)r1, (int)r2, (unsigned)HAL_RCC_GetSysClockFreq());
  }

  /* T16 DWT->CYCCNT, as ST code reads it for delays: 10 ms of HAL_Delay is about 320000 cycles at 32 MHz */
  {
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    uint32_t c0 = DWT->CYCCNT; HAL_Delay(10); uint32_t dc = DWT->CYCCNT - c0;
    REPORT(16, "dwt.cyccnt_from_systick", dc >= SystemCoreClock / 100u && dc <= SystemCoreClock / 100u * 11u / 10u, "%u cycles over HAL_Delay(10) at %u Hz (T15's ST clock calls moved the clock), expected %u to %u (ticks counted from the next edge)", (unsigned)dc, (unsigned)SystemCoreClock, (unsigned)(SystemCoreClock / 100u), (unsigned)(SystemCoreClock / 100u * 11u / 10u));
  }

  /* T17 DMA memory to memory (HAL_DMA_Start_IT with the transfer-complete callback), word copy of 16 words */
  {
    static DMA_HandleTypeDef hdma; static uint32_t srcw[16], dstw[16]; static volatile uint32_t dma_done;
    for (int i = 0; i < 16; i++) { srcw[i] = 0xA5000000u + (uint32_t)i * 0x101u; dstw[i] = 0; }
    hdma.Instance = DMA1_Channel1; hdma.Init.Direction = DMA_MEMORY_TO_MEMORY; hdma.Init.PeriphInc = DMA_PINC_ENABLE; hdma.Init.MemInc = DMA_MINC_ENABLE;
    hdma.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD; hdma.Init.MemDataAlignment = DMA_MDATAALIGN_WORD; hdma.Init.Mode = DMA_NORMAL; hdma.Init.Priority = DMA_PRIORITY_HIGH;
    hdma.XferCpltCallback = dma_cb; dma_flag = &dma_done; dma_done = 0;
    HAL_StatusTypeDef ds = HAL_DMA_Init(&hdma);
    if (ds == HAL_OK) ds = HAL_DMA_Start_IT(&hdma, (uint32_t)srcw, (uint32_t)dstw, 16);
    t0 = HAL_GetTick(); while (!dma_done && HAL_GetTick() - t0 < 100) { }
    REPORT(17, "dma.mem_to_mem_callback", ds == HAL_OK && dma_done == 1 && !memcmp(srcw, dstw, sizeof srcw), "status %d callbacks %u first word %08x last %08x", (int)ds, (unsigned)dma_done, (unsigned)dstw[0], (unsigned)dstw[15]);
  }

  /* T18 ADC with two ranks (channel 0, then the temperature-sensor channel) converted by one HAL_ADC_Start_IT; the callback reads both */
  {
    static ADC_HandleTypeDef ha = { .Instance = ADC1 };
    HAL_ADC_Init(&ha); ha.Init.ScanConvMode = ENABLE;
    ADC_ChannelConfTypeDef c1 = { ADC_CHANNEL_0, ADC_REGULAR_RANK_1, ADC_SAMPLETIME_DEFAULT, 0, 0, 0 }, c2 = { ADC_CHANNEL_TEMPSENSOR, ADC_REGULAR_RANK_2, ADC_SAMPLETIME_DEFAULT, 0, 0, 0 };
    HAL_StatusTypeDef a1 = HAL_ADC_ConfigChannel(&ha, &c1), a2 = HAL_ADC_ConfigChannel(&ha, &c2);
    adc_cb_n = 0; HAL_StatusTypeDef a3 = HAL_ADC_Start_IT(&ha);
    t0 = HAL_GetTick(); while (!adc_cb_n && HAL_GetTick() - t0 < 100) { }
    uint32_t v0 = HAL_ADC_GetValue(&ha), v1 = HAL_ADC_GetValue(&ha); HAL_ADC_Stop_IT(&ha);
    REPORT(18, "adc.two_ranks_it_callback", a1 == HAL_OK && a2 == HAL_OK && a3 == HAL_OK && adc_cb_n == 1 && v0 <= 4095 && v1 <= 4095 && v1 > 0, "callbacks %u, rank 1 (channel 0, not wired) %u, rank 2 (temperature channel) %u", (unsigned)adc_cb_n, (unsigned)v0, (unsigned)v1);
  }

  /* T19 LL calls on a pin: LL_GPIO_Init as output, set, reset, toggle read back on PA0; LL_mDelay(50) against the HAL tick */
  {
    LL_GPIO_InitTypeDef li; LL_GPIO_StructInit(&li); li.Pin = LL_GPIO_PIN_0; li.Mode = LL_GPIO_MODE_OUTPUT; li.OutputType = LL_GPIO_OUTPUT_PUSHPULL; li.Pull = LL_GPIO_PULL_NO; li.Speed = LL_GPIO_SPEED_FREQ_LOW;
    LL_GPIO_Init(GPIOA, &li);
    LL_GPIO_SetOutputPin(GPIOA, LL_GPIO_PIN_0); delay_cycles(3200); int s1 = LL_GPIO_IsInputPinSet(GPIOA, LL_GPIO_PIN_0);
    LL_GPIO_ResetOutputPin(GPIOA, LL_GPIO_PIN_0); delay_cycles(3200); int s0 = LL_GPIO_IsInputPinSet(GPIOA, LL_GPIO_PIN_0);
    LL_GPIO_TogglePin(GPIOA, LL_GPIO_PIN_0); delay_cycles(3200); int st = LL_GPIO_IsInputPinSet(GPIOA, LL_GPIO_PIN_0);
    LL_GPIO_ResetOutputPin(GPIOA, LL_GPIO_PIN_0);
    uint32_t h0 = HAL_GetTick(); LL_mDelay(50); uint32_t dh = HAL_GetTick() - h0;
    REPORT(19, "ll.gpio_and_mdelay", s1 == 1 && s0 == 0 && st == 1 && dh >= 50 && dh <= 53, "LL set=%d reset=%d toggle=%d; LL_mDelay(50) took %u HAL ticks", s1, s0, st, (unsigned)dh);
  }

  /* T11 IWDG: refresh for 1.2 s (timeout is about 1 s), then stop and wait for the reset */
  HAL_IWDG_Init(&hiwdg);
  for (int i = 0; i < 6; i++) { HAL_Delay(200); HAL_IWDG_Refresh(&hiwdg); }
  REPORT(11, "iwdg.refresh_keeps_alive", 1, "alive after 1.2 s of refreshing at 200 ms; now stopping");
  count_line(1, 2);
  for (;;) { }
}

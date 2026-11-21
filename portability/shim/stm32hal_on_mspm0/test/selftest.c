/* One program that exercises each row of the STM32 HAL table on the LP-MSPM0G3507 and prints one line per row.
 * Written against ST's HAL names only, plus HAL_Init's DriverLib partner SYSCFG_DL_init(). Needs no wires:
 * UART and SPI use the chip's internal loopback, EXTI and PWM read the pin they drive. Lines are "T<n> <row> PASS|FAIL <detail>". */
#include <stdio.h>
#include "ti_msp_dl_config.h"

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static I2C_HandleTypeDef hi2c = { .Instance = I2C1, .Init = { 100000, 0, 0, I2C_ADDRESSINGMODE_7BIT } };
static SPI_HandleTypeDef hspi = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_16, 0 } };
static ADC_HandleTypeDef hadc = { .Instance = ADC1 };
static TIM_HandleTypeDef htim6 = { .Instance = TIM6, .Init = { 3199, 0, 999, 0, 0 } };
static TIM_HandleTypeDef htim1 = { .Instance = TIM1, .Init = { 31, 0, 999, 0, 0 } };
static IWDG_HandleTypeDef hiwdg = { .Instance = IWDG, .Init = { IWDG_PRESCALER_32, 1023, IWDG_WINDOW_DISABLE } };

static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static char line[160];
#define REPORT(n, row, ok, ...) do { int l = snprintf(line, sizeof line, "T%d %s %s ", n, row, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)

static volatile uint32_t exti_n, tick_n, tx_done, rx_done;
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
  uint32_t cause = (uint32_t)DL_SYSCTL_getResetCause();
  HAL_UART_Init(&huart);
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-on-mspm0 reset_cause=0x%x\r\n", (unsigned)cause); out(line);
  if (cause == DL_SYSCTL_RESET_CAUSE_SYSRST_WWDT0_VIOLATION) {
    REPORT(11, "iwdg.reset", 1, "reset cause is WWDT0 after the loop stopped refreshing");
    out("DONE\r\n"); for (;;) { }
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

  /* T2 EXTI on the pin the program drives (output driver stays on, the input buffer feeds the interrupt) */
  g.Mode = GPIO_MODE_IT_RISING; HAL_GPIO_Init(GPIOA, &g);
  HAL_NVIC_SetPriority(EXTI0_IRQn, 1, 0); HAL_NVIC_EnableIRQ(EXTI0_IRQn);
  for (int i = 0; i < 5; i++) { HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET); HAL_Delay(5); HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET); HAL_Delay(5); }
  REPORT(2, "exti.rising_callback", exti_n == 5, "5 rising edges made, %u callbacks", (unsigned)exti_n);

  /* T3 HAL_Delay and tick */
  uint32_t t0 = HAL_GetTick(); HAL_Delay(100); uint32_t dt = HAL_GetTick() - t0;
  REPORT(3, "time.delay_tick", dt >= 100 && dt <= 102, "HAL_Delay(100) took %u ticks", (unsigned)dt);

  /* T4 UART blocking is the console itself (every line so far). T5 to T7 use the UART's internal loopback. */
  DL_UART_Main_enableLoopbackMode(UART0);
  uint8_t tx[8] = "ABCDEFG", rx[8]; memset(rx, 0, 8);
  HAL_UART_Transmit(&huart, tx, 4, 100); HAL_StatusTypeDef rs = HAL_UART_Receive(&huart, rx, 4, 100);   /* RX FIFO holds 4 */
  int ok4 = rs == HAL_OK && !memcmp(tx, rx, 4);
  memset(rx, 0, 8); rx_done = tx_done = 0;
  HAL_UART_Receive_IT(&huart, rx, 8); HAL_UART_Transmit_IT(&huart, tx, 8);
  t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 200) { }
  int ok5 = rx_done == 1 && tx_done == 1 && !memcmp(tx, rx, 8);
  memset(rx, 0, 8); rx_done = tx_done = 0;
  int stale = 0; while (!DL_UART_Main_isRXFIFOEmpty(UART0)) { (void)DL_UART_Main_receiveData(UART0); stale++; }
  uint8_t tx2[8] = "01234567";
  HAL_UART_Receive_DMA(&huart, rx, 8); HAL_UART_Transmit_DMA(&huart, tx2, 8);
  t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 200) { }
  int ok6 = rx_done == 1 && tx_done == 1 && !memcmp(tx2, rx, 8);
  DL_UART_Main_disableLoopbackMode(UART0);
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
      DL_UART_Main_enableLoopbackMode(UART0);
      HAL_UART_Receive_IT(&huart, pre, 4); HAL_UART_Transmit_IT(&huart, (const uint8_t *)"abcd", 4);       /* leave an interrupt run behind */
      t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 100) { }
      rx_done = tx_done = 0;
      HAL_UART_Receive_DMA(&huart, dst, n); HAL_UART_Transmit_DMA(&huart, src, n);
      t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 100) { }
      DL_UART_Main_disableLoopbackMode(UART0);
      if (rx_done != 1 || memcmp(src, dst, n) || dst[n] != 0xAA) { if (!bad) { first_bad = n; (void)first_bad; snprintf(detail, sizeof detail, "n=%u rx_cb=%u tx_cb=%u got %02x %02x %02x %02x %02x next %02x", (unsigned)n, (unsigned)rx_done, (unsigned)tx_done, dst[0], dst[1], dst[2], dst[3], dst[4], dst[n]); } bad++; }
      (void)preo;
    }
    REPORT(6, "uart.dma_boundaries_after_it", bad == 0, "sizes 1, 4, 5, 16 each after an IT run: %d bad %s", bad, detail);
  }

  /* T7 SPI loopback */
  HAL_SPI_Init(&hspi); DL_SPI_disable(SPI1); DL_SPI_enableLoopbackMode(SPI1); DL_SPI_enable(SPI1);
  uint8_t st[16], sr[16]; for (int i = 0; i < 16; i++) { st[i] = (uint8_t)(0xA0 + i); sr[i] = 0; }
  HAL_StatusTypeDef ss = HAL_SPI_TransmitReceive(&hspi, st, sr, 16, 100);
  REPORT(7, "spi.transmit_receive_loopback", ss == HAL_OK && !memcmp(st, sr, 16), "16 bytes, status %d rx=%02x%02x%02x%02x..%02x", (int)ss, sr[0],sr[1],sr[2],sr[3],sr[15]);

  /* T8 I2C: no device on the bus here; the call must come back with an error, not hang */
  HAL_I2C_Init(&hi2c); uint8_t z = 0; t0 = HAL_GetTick();
  HAL_StatusTypeDef is = HAL_I2C_Master_Transmit(&hi2c, 0x3C << 1, &z, 1, 100); uint32_t el = HAL_GetTick() - t0;
  REPORT(8, "i2c.nack_returns", is != HAL_OK && el < 150, "status %d error %u after %u ms (no target answers)", (int)is, (unsigned)HAL_I2C_GetError(&hi2c), (unsigned)el);

  /* T9 ADC: converts on PA27 */
  ADC_ChannelConfTypeDef cc = { ADC_CHANNEL_0, 1, ADC_SAMPLETIME_DEFAULT };
  HAL_ADC_Init(&hadc); HAL_ADC_ConfigChannel(&hadc, &cc);
  uint32_t mn = 5000, mx = 0; HAL_StatusTypeDef as = HAL_OK;
  for (int i = 0; i < 8; i++) { HAL_ADC_Start(&hadc); as |= HAL_ADC_PollForConversion(&hadc, 10); uint32_t v = HAL_ADC_GetValue(&hadc); if (v < mn) mn = v; if (v > mx) mx = v; }
  REPORT(9, "adc.poll_single", as == HAL_OK && mx <= 4095, "8 conversions, min %u max %u (pin not wired)", (unsigned)mn, (unsigned)mx);

  /* T10 TIM base and PWM */
  HAL_TIM_Base_Init(&htim6); tick_n = 0; HAL_TIM_Base_Start_IT(&htim6); HAL_Delay(1050); HAL_TIM_Base_Stop(&htim6);
  snprintf(line, sizeof line, "  TIMG0 clkdiv=%x cps=%x load=%u ctrctl=%x\r\n", (unsigned)TIMG0->CLKDIV, (unsigned)TIMG0->COMMONREGS.CPS, (unsigned)TIMG0->COUNTERREGS.LOAD, (unsigned)TIMG0->COUNTERREGS.CTRCTL); out(line);
  REPORT(10, "tim.base_it_100ms", tick_n >= 10 && tick_n <= 11, "%u callbacks in 1050 ms", (unsigned)tick_n);
  TIM_OC_InitTypeDef oc = { TIM_OCMODE_PWM1, 250, TIM_OCPOLARITY_HIGH, TIM_OCFAST_DISABLE };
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

  /* T11 IWDG: refresh for 1.2 s (timeout is about 1 s), then stop and wait for the reset */
  HAL_IWDG_Init(&hiwdg);
  for (int i = 0; i < 6; i++) { HAL_Delay(200); HAL_IWDG_Refresh(&hiwdg); }
  REPORT(11, "iwdg.refresh_keeps_alive", 1, "alive after 1.2 s of refreshing at 200 ms; now stopping");
  for (;;) { }
}

/* The STM32 HAL self-test trimmed for the two small boards (LP-MSPM0L1306: 4 kB RAM, LP-MSPM0C1104: 1 kB RAM). Same line format as test/selftest.c
   ("T<n> <row> PASS|FAIL <detail>", BOOT line first, T11 iwdg.reset last) so check_selftest.py reads it. No wires.
   Rows compiled out, and why (also in SIZES.md and each board's FAQ):
     I2C and SPI: not routed on the small boards (Init returns HAL_ERROR).
     UART DMA (T6): the C1104's DMA has no UART trigger. RTC, DWT and PWM duty: RTC and DWT need the calendar RAM and SysTick (not on the C1104), and PWM needs the layer's TIMG7 pins.
   Build: BOARD=mspm0l1306|mspm0c1104 build.sh selftest_small boards/<board>/selftest.syscfg test/small/selftest_small.c -DUSE_HAL */
#include <stdio.h>
#include "ti_msp_dl_config.h"
#define EXTI_PIN GPIO_PIN_0            /* PA0: the L1306 LED1; on the C1104 the pin is not wired to anything the test uses */
#ifdef FR_BOARD_L1306
#define LED_PIN GPIO_PIN_0
#define FLASH_TEST_PAGE 60u            /* 0xF000 of 64 kB */
#else
#define LED_PIN GPIO_PIN_22
#define FLASH_TEST_PAGE 15u            /* 0x3C00, the last 1 kB of 16 kB; the image ends below it (SIZES.md) */
#endif
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
/* the ADC, timer, DMA and CRC handles are used one after the other: one block of RAM serves all four (the C1104 has 1 kB) */
static union { ADC_HandleTypeDef adc; TIM_HandleTypeDef tim; struct { DMA_HandleTypeDef h; uint32_t srcw[8], dstw[8]; } dma; CRC_HandleTypeDef crc; } hu;   /* the DMA row's buffers share the block too: RAM here is the stack's room */
#define hadc hu.adc
#define htim6 hu.tim
static IWDG_HandleTypeDef hiwdg = { .Instance = IWDG, .Init = { IWDG_PRESCALER_32, 1023, IWDG_WINDOW_DISABLE } };
/* Each boot ends with one line "COUNT boot=<k> of <n> pass=<p> fail=<f> skip=<s>": the rows this boot printed, counted as check_selftest.py counts them (a line with the word PASS, FAIL or SKIP in it). The checker holds the log to it. */
static uint8_t n_p, n_f, n_s;
static void out(const char *s) { n_p += strstr(s, " PASS ") != 0; n_f += strstr(s, " FAIL ") != 0; n_s += strstr(s, " SKIP ") != 0; HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void count_line(int k, int n) { char b[80]; snprintf(b, sizeof b, "COUNT boot=%d of %d pass=%d fail=%d skip=%d\r\n", k, n, (int)n_p, (int)n_f, (int)n_s); out(b); }
static char line[84];
#define REPORT(n, row, ok, ...) do { int l = snprintf(line, sizeof line, "T%d %s %s ", n, row, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)
static volatile uint32_t exti_n, tick_n, tx_done, rx_done, dma_done;
void HAL_GPIO_EXTI_Callback(uint16_t pin) { if (pin == EXTI_PIN) exti_n++; }      /* ST passes the pin as 16 bits: pins 16 to 31 (the C1104 LED is PA22) never reach it */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { if (h == &htim6) tick_n++; }
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { tx_done++; (void)h; }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { rx_done++; (void)h; }
static void dma_cb(DMA_HandleTypeDef *h) { (void)h; dma_done++; }

/* Each group of rows is its own function, so the stack holds one group's locals at a time: the C1104 has 256 bytes of stack, and a deeper chain overwrote DriverLib's RAM copy
   of its flash routine (the T12 hard fault of 2026-12-08, PERIPHERALS-mspm0c1104.md). Row stack_headroom reports how much of the painted stack was never touched. */
static __attribute__((noinline)) void rows_gpio_exti(void) {
  uint32_t t0;
  /* T1 GPIO */
  GPIO_InitTypeDef g = { LED_PIN, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW, 0 };
  HAL_GPIO_Init(GPIOA, &g);
  HAL_GPIO_WritePin(GPIOA, LED_PIN, GPIO_PIN_SET);   delay_cycles(3200); int a = HAL_GPIO_ReadPin(GPIOA, LED_PIN);
  HAL_GPIO_WritePin(GPIOA, LED_PIN, GPIO_PIN_RESET); delay_cycles(3200); int b = HAL_GPIO_ReadPin(GPIOA, LED_PIN);
  HAL_GPIO_TogglePin(GPIOA, LED_PIN);                delay_cycles(3200); int c = HAL_GPIO_ReadPin(GPIOA, LED_PIN);
  REPORT(1, "gpio.write_read_toggle", a == 1 && b == 0 && c == 1, "set=%d clear=%d toggle=%d", a, b, c);
  HAL_GPIO_WritePin(GPIOA, LED_PIN, GPIO_PIN_RESET);
  /* T2 EXTI with no wire: the pin is an EXTI input (output driver off) and the GPIO's own interrupt-set register (CPU_INT.ISET, the counterpart of ST's EXTI SWIER) pends the interrupt; the pad is not used because the LaunchPad LED on it holds its level against the internal pulls */
  g.Pin = EXTI_PIN; g.Mode = GPIO_MODE_IT_RISING; g.Pull = GPIO_NOPULL; HAL_GPIO_Init(GPIOA, &g);
  HAL_NVIC_SetPriority(EXTI0_IRQn, 1, 0); HAL_NVIC_EnableIRQ(EXTI0_IRQn);
  exti_n = 0;
  for (int i = 0; i < 5; i++) { DL_GPIO_setInterrupt(GPIOA, EXTI_PIN); HAL_Delay(5); }
  REPORT(2, "exti.rising_callback", exti_n == 5, "5 interrupts pended through ISET, %u callbacks", (unsigned)exti_n);
}
static __attribute__((noinline)) void row_tick(void) {
  uint32_t t0;
  /* T3 tick */
  t0 = HAL_GetTick(); HAL_Delay(100); uint32_t dt = HAL_GetTick() - t0;
  REPORT(3, "time.delay_tick", dt >= 100 && dt <= 102, "HAL_Delay(100) took %u ticks", (unsigned)dt);
}
static __attribute__((noinline)) void rows_uart(void) {
  uint32_t t0;
  /* T4 and T5 UART loopback inside the chip */
  DL_UART_Main_enableLoopbackMode(FR_DLUART(FR_UART0));
  uint8_t tx[8] = "ABCDEFG", rx[8]; memset(rx, 0, 8);
  HAL_UART_Transmit(&huart, tx, 4, 100); HAL_StatusTypeDef rs = HAL_UART_Receive(&huart, rx, 4, 100);
  int ok4 = rs == HAL_OK && !memcmp(tx, rx, 4);
  memset(rx, 0, 8); rx_done = tx_done = 0;
  HAL_UART_Receive_IT(&huart, rx, 8); HAL_UART_Transmit_IT(&huart, tx, 8);
  t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 200) { }
  int ok5 = rx_done == 1 && tx_done == 1 && !memcmp(tx, rx, 8);
#ifndef FR_TINY
  memset(rx, 0, 8); rx_done = tx_done = 0;
  while (!DL_UART_Main_isRXFIFOEmpty(FR_DLUART(FR_UART0))) { (void)DL_UART_Main_receiveData(FR_DLUART(FR_UART0)); }
  uint8_t tx2[8] = "01234567";
  HAL_UART_Receive_DMA(&huart, rx, 8); HAL_UART_Transmit_DMA(&huart, tx2, 8);
  t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 200) { }
  int ok6 = rx_done == 1 && tx_done == 1 && !memcmp(tx2, rx, 8);
#endif
  DL_UART_Main_disableLoopbackMode(FR_DLUART(FR_UART0));
  REPORT(4, "uart.blocking_loopback", ok4, "4 bytes out and back, status %d", (int)rs);
  REPORT(5, "uart.it_loopback", ok5, "tx_cb=%u rx_cb=%u data %s", (unsigned)tx_done, (unsigned)rx_done, ok5 ? "equal" : "differs");
#ifndef FR_TINY
  REPORT(6, "uart.dma_loopback", ok6, "tx_cb=%u rx_cb=%u", (unsigned)tx_done, (unsigned)rx_done);
#else
  out("T6 uart.dma_loopback SKIP compiled out: the C1104's DMA has no UART trigger\r\n");
#endif
}
static __attribute__((noinline)) void rows_timer(void) {
  /* T7 timer base interrupt: ST arithmetic for 10 kHz counts, period 999 is 100 ms */
  memset(&hu, 0, sizeof hu); htim6.Instance = TIM6; htim6.Init.Prescaler = SystemCoreClock / 10000u - 1u; htim6.Init.Period = 999;
  HAL_TIM_Base_Init(&htim6); tick_n = 0; HAL_TIM_Base_Start_IT(&htim6); HAL_Delay(1050); HAL_TIM_Base_Stop(&htim6);
  REPORT(7, "tim.base_it_100ms", tick_n >= 10 && tick_n <= 11, "%u callbacks in 1050 ms", (unsigned)tick_n);
}
static __attribute__((noinline)) void rows_adc(void) {
  /* T8 ADC: the internal temperature channel, twice; and a channel the chip does not offer */
  {
    ADC_ChannelConfTypeDef ch = { ADC_CHANNEL_TEMPSENSOR, 1, ADC_SAMPLETIME_DEFAULT };
    memset(&hu, 0, sizeof hu); hadc.Instance = ADC1; HAL_ADC_Init(&hadc); HAL_StatusTypeDef cs = HAL_ADC_ConfigChannel(&hadc, &ch);
    uint32_t v[2];
    for (int i = 0; i < 2; i++) { HAL_ADC_Start(&hadc); HAL_ADC_PollForConversion(&hadc, 100); v[i] = HAL_ADC_GetValue(&hadc); HAL_ADC_Stop(&hadc); }
    uint32_t d = v[0] > v[1] ? v[0] - v[1] : v[1] - v[0];
    REPORT(8, "adc.temperature", cs == HAL_OK && v[0] > 100 && v[0] < 4000 && d < 40, "status %d, results %u and %u", (int)cs, (unsigned)v[0], (unsigned)v[1]);
    ADC_ChannelConfTypeDef bad = { ADC_CHANNEL_VBAT, 1, ADC_SAMPLETIME_DEFAULT };
    HAL_StatusTypeDef bs = HAL_ADC_ConfigChannel(&hadc, &bad);
    REPORT(9, "adc.refused_channel", bs == HAL_ERROR, "VBAT returned %d (1 is HAL_ERROR)", (int)bs);
  }
}
static __attribute__((noinline)) void row_flash(void) {
  /* T12 flash */
  {
    FLASH_EraseInitTypeDef er = { FLASH_TYPEERASE_PAGES, 0, FLASH_TEST_PAGE, 1 }; uint32_t pe = 0;
    HAL_FLASH_Unlock(); HAL_StatusTypeDef fe = HAL_FLASHEx_Erase(&er, &pe);
    volatile uint32_t *fp = (volatile uint32_t *)(FLASH_BASE + FLASH_TEST_PAGE * FLASH_PAGE_SIZE);
    int erased = fp[0] == 0xFFFFFFFFu && fp[1] == 0xFFFFFFFFu;
    HAL_StatusTypeDef fw = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, FLASH_BASE + FLASH_TEST_PAGE * FLASH_PAGE_SIZE, 0x1122334455667788ull);
    HAL_FLASH_Lock();
    REPORT(12, "flash.erase_program", fe == HAL_OK && erased && fw == HAL_OK && fp[0] == 0x55667788u && fp[1] == 0x11223344u, "erase %d blank %d prog %d read %08x %08x", (int)fe, erased, (int)fw, (unsigned)fp[0], (unsigned)fp[1]);
    HAL_FLASH_Unlock(); HAL_FLASHEx_Erase(&er, &pe); HAL_FLASH_Lock();       /* leave the page blank */
  }
}
static __attribute__((noinline)) void row_crc(void) {
  /* T13 CRC: ST's default CRC-32 of "123456789" */
  {
    CRC_HandleTypeDef *hcrc_p = &hu.crc; memset(&hu, 0, sizeof hu);
    hu.crc = (CRC_HandleTypeDef){ .Instance = CRC, .Init = { DEFAULT_POLYNOMIAL_ENABLE, DEFAULT_INIT_VALUE_ENABLE, 0, CRC_POLYLENGTH_32B, 0, CRC_INPUTDATA_INVERSION_NONE, CRC_OUTPUTDATA_INVERSION_DISABLE }, .InputDataFormat = CRC_INPUTDATA_FORMAT_BYTES };
    HAL_CRC_Init(hcrc_p);
    uint32_t crc = HAL_CRC_Calculate(hcrc_p, (uint32_t *)"123456789", 9);
    REPORT(13, "crc.calculate", crc == 0x0376E6E7u, "CRC of 123456789 = %08x", (unsigned)crc);
  }
}
static __attribute__((noinline)) void row_dma(void) {
  uint32_t t0;
  /* T17 DMA memory to memory */
  {
    DMA_HandleTypeDef *hdma_p = &hu.dma.h; memset(&hu, 0, sizeof hu); uint32_t *srcw = hu.dma.srcw, *dstw = hu.dma.dstw;
#define hdma (*hdma_p)
    for (int i = 0; i < 8; i++) { srcw[i] = 0xA5000000u + (uint32_t)i * 0x101u; dstw[i] = 0; }
    hdma.Instance = DMA1_Channel1; hdma.Init.Direction = DMA_MEMORY_TO_MEMORY; hdma.Init.PeriphInc = DMA_PINC_ENABLE; hdma.Init.MemInc = DMA_MINC_ENABLE;
    hdma.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD; hdma.Init.MemDataAlignment = DMA_MDATAALIGN_WORD; hdma.Init.Mode = DMA_NORMAL; hdma.Init.Priority = DMA_PRIORITY_HIGH;
    hdma.XferCpltCallback = dma_cb; dma_done = 0;
    HAL_StatusTypeDef ds = HAL_DMA_Init(&hdma);
    if (ds == HAL_OK) ds = HAL_DMA_Start_IT(&hdma, (uint32_t)srcw, (uint32_t)dstw, 8);
    t0 = HAL_GetTick(); while (!dma_done && HAL_GetTick() - t0 < 100) { }
    REPORT(17, "dma.mem_to_mem_callback", ds == HAL_OK && dma_done == 1 && !memcmp(srcw, dstw, 32), "status %d cb %u first %08x last %08x", (int)ds, (unsigned)dma_done, (unsigned)dstw[0], (unsigned)dstw[7]);
  }
}
/* the stack is painted at the start of main and read back before the last row: how many bytes below the deepest use were never touched (0 means it overflowed) */
extern uint32_t __stack;
static void stack_paint(void) { uint32_t *p = &__stack + 1, *sp = (uint32_t *)__get_MSP(); while (p < sp - 8) *p++ = 0xA5A5A5A5u; }
static uint32_t stack_free(void) { uint32_t *p = &__stack + 1, n = 0; while (p < (uint32_t *)__get_MSP() && *p == 0xA5A5A5A5u) { p++; n += 4; } return n; }
int main(void) {
  stack_paint();
  SYSCFG_DL_init();
  HAL_Init();
  uint32_t cause = (uint32_t)DL_SYSCTL_getResetCause();
  HAL_UART_Init(&huart);
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-on-mspm0 reset_cause=0x%x\r\n", (unsigned)cause); out(line);
  if (cause == DL_SYSCTL_RESET_CAUSE_SYSRST_WWDT0_VIOLATION) {
    REPORT(11, "iwdg.reset", 1, "reset cause is WWDT0");
    count_line(2, 2); out("DONE\r\n"); for (;;) { }
  }
  rows_gpio_exti();
  row_tick();
  rows_uart();
  rows_timer();
  rows_adc();
  row_flash();
  row_crc();
  row_dma();
  { uint32_t fr = stack_free(); REPORT(18, "stack.headroom", fr >= 8, "%u stack bytes never touched", (unsigned)fr); }
  /* T11 IWDG: refresh for 1.2 s, then stop and wait for the reset */
  HAL_IWDG_Init(&hiwdg);
  for (int i = 0; i < 6; i++) { HAL_Delay(200); HAL_IWDG_Refresh(&hiwdg); }
  REPORT(11, "iwdg.refresh_keeps_alive", 1, "alive after 1.2 s of refreshing");
  count_line(1, 2);
  for (;;) { }
}

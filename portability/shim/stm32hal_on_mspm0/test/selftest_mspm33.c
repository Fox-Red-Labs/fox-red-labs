/* The shim's self-test on the LP-MSPM33C321A: the rows that need no wire and no header pin. One line per row, "T<n> <row> PASS|FAIL <detail>",
   written to the backchannel UART (UC12) and, because a BoosterPack can cover those pins, to the RAM buffer fr_log that run_image.py reads back over the probe.
   GPIO and EXTI rows use the RGB LED pins (PA2 blue, PC27 green) and read their own output back; UART rows use the UART's internal loopback.
   Nothing here drives a BoosterPack header pin and PA21 is never touched. */
#include <stdio.h>
#include "ti_msp_dl_config.h"

char fr_log[6144]; volatile uint32_t fr_log_n; volatile uint32_t fr_done;
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static TIM_HandleTypeDef htim6 = { .Instance = TIM6, .Init = { 3199, 0, 999, 0, 0, 0 } };       /* 3200 x 1000 counts of the 32 MHz clock = 100 ms */
static TIM_HandleTypeDef htim1 = { .Instance = TIM1, .Init = { 31, 0, 999, 0, 0, 0 } };
static void out(const char *s) {
  uint32_t n = (uint32_t)strlen(s);
  for (uint32_t i = 0; i < n && fr_log_n < sizeof fr_log - 1; i++) fr_log[fr_log_n++] = s[i];
  HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)n, 1000);
}
static char line[256];
#define REPORT(n, row, ok, ...) do { int l = snprintf(line, sizeof line, "T%d %s %s ", n, row, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)

static volatile uint32_t exti_n, tick_n, tx_done, rx_done, dma_n, md_arm, md_t0, err_n;
extern uint32_t fr_uart_idle_spin;
static void dma_cb(DMA_HandleTypeDef *h) { (void)h; dma_n++; }
void HAL_GPIO_EXTI_Callback(uint16_t pin) { if (pin == GPIO_PIN_2) exti_n++; }
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { if (h == &htim6) { tick_n++; if (md_arm) { md_arm = 0; uwTick = md_t0 + 0xFFFFFFFFu; } } }   /* md_arm: jump the tick to the end of a HAL_MAX_DELAY wait */
static volatile uint32_t pw_n[5];
void HAL_TIM_PWM_PulseFinishedCallback(TIM_HandleTypeDef *h) { if (h == &htim1) switch (h->Channel) { case HAL_TIM_ACTIVE_CHANNEL_1: pw_n[1]++; break; case HAL_TIM_ACTIVE_CHANNEL_2: pw_n[2]++; break; case HAL_TIM_ACTIVE_CHANNEL_3: pw_n[3]++; break; case HAL_TIM_ACTIVE_CHANNEL_4: pw_n[4]++; break; default: break; } }
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h) { (void)h; err_n++; }
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h) { tx_done++; (void)h; }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { rx_done++; (void)h; }

int main(void) {
  SYSCFG_DL_init();
  HAL_Init();
  HAL_UART_Init(&huart);
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-on-mspm33 SystemCoreClock=%u\r\n", (unsigned)SystemCoreClock); out(line);

  /* T1 GPIO: PC27 is the green LED; read the pin back after each write */
  GPIO_InitTypeDef g = { GPIO_PIN_27, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW, 0 };
  HAL_GPIO_Init(GPIOC, &g);
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_27, GPIO_PIN_SET);   delay_cycles(3200); int a = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_27);
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_27, GPIO_PIN_RESET); delay_cycles(3200); int b = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_27);
  HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_27);                delay_cycles(3200); int c = HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_27);
  REPORT(1, "gpio.write_read_toggle", a == 1 && b == 0 && c == 1, "set=%d clear=%d toggle=%d", a, b, c);
  HAL_GPIO_WritePin(GPIOC, GPIO_PIN_27, GPIO_PIN_RESET);

  /* T2 EXTI on PA2 with no wire: the pin is an EXTI input (output driver off) and the GPIO's own interrupt-set register (CPU_INT.ISET, the counterpart of ST's EXTI SWIER) pends the interrupt; the pad is not used because the LaunchPad LED on it holds its level against the internal pulls */
  GPIO_InitTypeDef e = { GPIO_PIN_2, GPIO_MODE_IT_RISING, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW, 0 };
  HAL_GPIO_Init(GPIOA, &e);
  HAL_NVIC_SetPriority(EXTI2_IRQn, 1, 0); HAL_NVIC_EnableIRQ(EXTI2_IRQn);
  exti_n = 0;
  for (int i = 0; i < 5; i++) { DL_GPIO_setInterrupt(GPIOA, GPIO_PIN_2); HAL_Delay(5); }
  REPORT(2, "exti.rising_callback", exti_n == 5, "5 interrupts pended through ISET, %u callbacks", (unsigned)exti_n);
  HAL_NVIC_DisableIRQ(EXTI2_IRQn);

  /* T3 HAL_Delay and tick */
  uint32_t t0 = HAL_GetTick(); HAL_Delay(100); uint32_t dt = HAL_GetTick() - t0;
  REPORT(3, "time.delay_tick", dt >= 100 && dt <= 102, "HAL_Delay(100) took %u ticks", (unsigned)dt);

  /* T4 to T6 UART blocking, interrupt and DMA through the UART's internal loopback */
  DL_UART_Main_enableLoopbackMode(UC12);
  uint8_t tx[8] = { 'M', 'S', 'P', '!', 0x55, 0xAA, 0x00, 0xFF }, rx[8] = { 0 };
  HAL_UART_Transmit(&huart, tx, 4, 100); HAL_StatusTypeDef rs = HAL_UART_Receive(&huart, rx, 4, 100);
  int ok4 = rs == HAL_OK && !memcmp(tx, rx, 4);
  memset(rx, 0, sizeof rx); rx_done = tx_done = 0;
  HAL_UART_Receive_IT(&huart, rx, 8); HAL_UART_Transmit_IT(&huart, tx, 8);
  t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 200) { }
  int ok5 = rx_done == 1 && tx_done == 1 && !memcmp(tx, rx, 8);
  unsigned txd5 = tx_done, rxd5 = rx_done;
  int stale = 0; while (!DL_UART_Main_isRXFIFOEmpty(UC12)) { (void)DL_UART_Main_receiveData(UC12); stale++; }
  uint8_t tx2[8] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88 }; memset(rx, 0, sizeof rx); rx_done = tx_done = 0;
  HAL_UART_Receive_DMA(&huart, rx, 8); HAL_UART_Transmit_DMA(&huart, tx2, 8);
  t0 = HAL_GetTick(); while ((!rx_done || !tx_done) && HAL_GetTick() - t0 < 200) { }
  int ok6 = rx_done == 1 && tx_done == 1 && !memcmp(tx2, rx, 8);
  DL_UART_Main_disableLoopbackMode(UC12);
  REPORT(4, "uart.blocking_loopback", ok4, "4 bytes out and back, status %d", (int)rs);
  REPORT(5, "uart.it_loopback", ok5, "tx_cb=%u rx_cb=%u data %s", txd5, rxd5, ok5 ? "equal" : "differs");
  REPORT(6, "uart.dma_loopback", ok6, "stale=%d tx_cb=%u rx_cb=%u rx=%02x%02x%02x%02x%02x%02x%02x%02x", stale, (unsigned)tx_done, (unsigned)rx_done, rx[0],rx[1],rx[2],rx[3],rx[4],rx[5],rx[6],rx[7]);

  /* T10 timers: TIM6 (TIMG8_0) update interrupt every 100 ms; TIM1 (TIMA0_0) PWM duty read at the counter */
  HAL_TIM_Base_Init(&htim6); tick_n = 0; HAL_TIM_Base_Start_IT(&htim6); HAL_Delay(1050); HAL_TIM_Base_Stop(&htim6);
  REPORT(10, "tim.base_it_100ms", tick_n >= 10 && tick_n <= 11, "%u callbacks in 1050 ms", (unsigned)tick_n);
  TIM_OC_InitTypeDef oc = { TIM_OCMODE_PWM1, 250, TIM_OCPOLARITY_HIGH, TIM_OCNPOLARITY_HIGH, TIM_OCFAST_DISABLE, 0, 0 };
  HAL_TIM_PWM_Init(&htim1); HAL_TIM_PWM_ConfigChannel(&htim1, &oc, TIM_CHANNEL_1); HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1);
  uint32_t hi1 = 0, hi2 = 0, n = 40000, cmp1 = TIMA0_0->COUNTERREGS.CC_01[0];
  for (uint32_t i = 0; i < n; i++) if (TIMA0_0->COUNTERREGS.CTR > cmp1) hi1++;
  __HAL_TIM_SET_COMPARE(&htim1, TIM_CHANNEL_1, 750);
  uint32_t cmp2 = TIMA0_0->COUNTERREGS.CC_01[0];
  for (uint32_t i = 0; i < n; i++) if (TIMA0_0->COUNTERREGS.CTR > cmp2) hi2++;
  uint32_t d1 = hi1 * 1000u / n, d2 = hi2 * 1000u / n;
  REPORT(10, "tim.pwm_counter_duty", d1 > 200 && d1 < 300 && d2 > 700 && d2 < 800, "pulse 250 of 1000: counter above compare %u.%u%% of samples; pulse 750: %u.%u%%; get_compare %u",
         (unsigned)(d1/10), (unsigned)(d1%10), (unsigned)(d2/10), (unsigned)(d2%10), (unsigned)__HAL_TIM_GET_COMPARE(&htim1, TIM_CHANNEL_1));
  HAL_TIM_PWM_Stop(&htim1, TIM_CHANNEL_1);

  /* T15 clock facts the program reads */
  REPORT(15, "rcc.clock_reads", HAL_RCC_GetSysClockFreq() == SystemCoreClock && HAL_RCC_GetHCLKFreq() == SystemCoreClock, "SYSCLK %u HCLK %u SystemCoreClock %u", (unsigned)HAL_RCC_GetSysClockFreq(), (unsigned)HAL_RCC_GetHCLKFreq(), (unsigned)SystemCoreClock);

  /* T16 the real DWT cycle counter (the M33 has one; the MSPM0 layer emulates it from SysTick) */
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk; DWT->CYCCNT = 0; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
  uint32_t c0 = DWT->CYCCNT; HAL_Delay(10); uint32_t dc = DWT->CYCCNT - c0;
  REPORT(16, "dwt.cyccnt_hardware", dc >= SystemCoreClock / 100u && dc <= SystemCoreClock / 100u * 11u / 10u, "%u cycles over HAL_Delay(10) at %u Hz", (unsigned)dc, (unsigned)SystemCoreClock);

  /* T17 DMA memory to memory, 16 words */
  { static uint32_t srcw[16], dstw[16]; static DMA_HandleTypeDef hdma;
    for (int i = 0; i < 16; i++) { srcw[i] = 0xA5000000u + (uint32_t)i * 0x01010101u; dstw[i] = 0; }
    hdma.Init.Direction = DMA_MEMORY_TO_MEMORY; hdma.Init.PeriphInc = DMA_PINC_ENABLE; hdma.Init.MemInc = DMA_MINC_ENABLE;
    hdma.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD; hdma.Init.MemDataAlignment = DMA_MDATAALIGN_WORD; hdma.XferCpltCallback = dma_cb;
    HAL_StatusTypeDef ds = HAL_DMA_Init(&hdma); if (ds == HAL_OK) ds = HAL_DMA_Start_IT(&hdma, (uint32_t)srcw, (uint32_t)dstw, 16);
    t0 = HAL_GetTick(); while (!dma_n && HAL_GetTick() - t0 < 100) { }
    REPORT(17, "dma.mem_to_mem_it", ds == HAL_OK && dma_n == 1 && !memcmp(srcw, dstw, sizeof srcw), "status %d callbacks %u data %s", (int)ds, (unsigned)dma_n, !memcmp(srcw, dstw, sizeof srcw) ? "equal" : "differs");
  }

  /* T18 SPI controller on UC2 through its internal loopback (the image is built with -DFR_SPI_INTERNAL_LOOPBACK: no pin is touched): bytes out come back, and bad calls are refused */
  { static SPI_HandleTypeDef hs = { .Instance = SPI1, .Init = { SPI_MODE_MASTER, SPI_DIRECTION_2LINES, SPI_DATASIZE_8BIT, SPI_POLARITY_LOW, SPI_PHASE_1EDGE, SPI_NSS_SOFT, SPI_BAUDRATEPRESCALER_32, SPI_FIRSTBIT_MSB, 0, 0, 7, 0, 0, 0, 0, 0, 0 } };
    HAL_StatusTypeDef i0 = HAL_SPI_Init(&hs); uint8_t t8[16], r8[16]; for (int i = 0; i < 16; i++) t8[i] = (uint8_t)(0xA0 + i * 7); memset(r8, 0, sizeof r8);
    HAL_StatusTypeDef x0 = HAL_SPI_TransmitReceive(&hs, t8, r8, 16, 100); int same = !memcmp(t8, r8, 16);
    uint8_t r1[4] = { 0 }; HAL_StatusTypeDef x1 = HAL_SPI_Transmit(&hs, t8, 4, 100);
    HAL_StatusTypeDef x2 = HAL_SPI_Receive(&hs, r1, 4, 100); int ff = r1[0] == 0xFF && r1[3] == 0xFF;       /* a receive sends 0xFF, so loopback returns 0xFF */
    static volatile uint32_t spi_cb; spi_cb = 0;
    HAL_StatusTypeDef x3 = HAL_SPI_TransmitReceive_IT(&hs, t8, r8, 8);
    HAL_StatusTypeDef e1 = HAL_SPI_TransmitReceive(&hs, t8, r8, 0, 100), e2 = HAL_SPI_TransmitReceive(&hs, 0, 0, 4, 100), e3 = HAL_SPI_TransmitReceive(0, t8, r8, 4, 100), e4 = HAL_SPI_Transmit(&hs, 0, 4, 100);
    SPI_HandleTypeDef hbad = hs; hbad.Instance = (SPI_TypeDef *)0; HAL_StatusTypeDef e5 = HAL_SPI_Init(&hbad); hbad.Instance = SPI1; hbad.Init.Mode = 0; HAL_StatusTypeDef e6 = HAL_SPI_Init(&hbad);
    hbad.Init.Mode = SPI_MODE_MASTER; hbad.Init.DataSize = SPI_DATASIZE_16BIT; HAL_StatusTypeDef e7 = HAL_SPI_Init(&hbad);
    int bad_ok = e1 == HAL_ERROR && e2 == HAL_ERROR && e3 == HAL_ERROR && e4 == HAL_ERROR && e5 == HAL_ERROR && e6 == HAL_ERROR && e7 == HAL_ERROR;
    HAL_StatusTypeDef again = HAL_SPI_Init(&hs); HAL_StatusTypeDef x4 = HAL_SPI_TransmitReceive(&hs, t8, r8, 16, 100);
    REPORT(18, "spi.internal_loopback", i0 == HAL_OK && x0 == HAL_OK && same && x1 == HAL_OK && x2 == HAL_OK && ff && x3 == HAL_OK && bad_ok && again == HAL_OK && x4 == HAL_OK && !memcmp(t8, r8, 16),
           "init %d; 16 bytes out and back %s (status %d); Transmit %d, Receive %d (0xFF %s), _IT %d; bad calls %d %d %d %d %d %d %d (all must be %d); re-Init %d then 16 bytes %s", (int)i0, same ? "equal" : "differ", (int)x0, (int)x1, (int)x2, ff ? "yes" : "no", (int)x3, (int)e1, (int)e2, (int)e3, (int)e4, (int)e5, (int)e6, (int)e7, (int)HAL_ERROR, (int)again, !memcmp(t8, r8, 16) ? "equal" : "differ");
    HAL_SPI_DeInit(&hs); }

  /* T19 ADC (HSADC, 12 bits, internal 2.5 V reference) on PA25, a header pin the Education BoosterPack does not use: the pad's own pull-up and pull-down are the signal (nothing is wired): high pad reads near full scale, low pad near zero */
  { static ADC_HandleTypeDef ha = { .Instance = ADC1 }; ADC_ChannelConfTypeDef cc = { ADC_CHANNEL_2, ADC_REGULAR_RANK_1, ADC_SAMPLETIME_DEFAULT, 0, 0, 0, 0, 0, 0, 0 };
    HAL_StatusTypeDef i0 = HAL_ADC_Init(&ha), c0 = HAL_ADC_ConfigChannel(&ha, &cc);
    uint32_t pincm = IOMUX_PINCM55;                                   /* PA25 */
    uint32_t hi = 0, lo = 0, hi2 = 0; HAL_StatusTypeDef s1 = HAL_ERROR, p1 = HAL_ERROR, s2 = HAL_ERROR, p2 = HAL_ERROR;
    DL_GPIO_initDigitalInputFeatures(pincm, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE); HAL_Delay(2);
    s1 = HAL_ADC_Start(&ha); p1 = HAL_ADC_PollForConversion(&ha, 20); hi = HAL_ADC_GetValue(&ha);
    DL_GPIO_initDigitalInputFeatures(pincm, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_DOWN, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE); HAL_Delay(2);
    s2 = HAL_ADC_Start(&ha); p2 = HAL_ADC_PollForConversion(&ha, 20); lo = HAL_ADC_GetValue(&ha);
    DL_GPIO_initDigitalInputFeatures(pincm, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE); HAL_Delay(2);
    HAL_ADC_Start(&ha); HAL_ADC_PollForConversion(&ha, 20); hi2 = HAL_ADC_GetValue(&ha);
    DL_GPIO_initDigitalInputFeatures(pincm, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_NONE, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
    static ADC_HandleTypeDef hb = { .Instance = ADC1 }; ADC_ChannelConfTypeDef bad = { 17, ADC_REGULAR_RANK_1, 0, 0, 0, 0, 0, 0, 0, 0 };
    ADC_HandleTypeDef h2 = { .Instance = ADC2 };
    HAL_StatusTypeDef e1 = HAL_ADC_ConfigChannel(&ha, &bad), e2 = HAL_ADC_Init(&h2), e3 = HAL_ADC_Init(0), e4 = HAL_ADC_Start_DMA(&ha, 0, 1), e5 = HAL_ADC_ConfigChannel(&hb, &cc), e6 = HAL_ADC_Start(&hb);
    int bad_ok = e1 == HAL_ERROR && e2 == HAL_ERROR && e3 == HAL_ERROR && e4 == HAL_ERROR && e5 == HAL_ERROR && e6 == HAL_ERROR;
    REPORT(19, "adc.pad_pull_up_and_down", i0 == HAL_OK && c0 == HAL_OK && s1 == HAL_OK && p1 == HAL_OK && s2 == HAL_OK && p2 == HAL_OK && hi > 3800u && lo < 300u && hi2 > 3800u && bad_ok,
           "init %d, channel %d; pad pulled up reads %u, pulled down %u, up again %u (of 4095; the 2.5 V reference is below the 3.3 V pad); bad calls %d %d %d %d %d %d (all must be %d)", (int)i0, (int)c0, (unsigned)hi, (unsigned)lo, (unsigned)hi2, (int)e1, (int)e2, (int)e3, (int)e4, (int)e5, (int)e6, (int)HAL_ERROR);
    HAL_ADC_DeInit(&ha); }

  /* T20 HAL_Delay(HAL_MAX_DELAY) waits (Codex finding 8): the tick is jumped to the end of the wait by a timer callback 100 ms in; the DWT cycle counter says how long the call really took */
  { uint32_t c0 = DWT->CYCCNT; md_t0 = HAL_GetTick(); md_arm = 1; HAL_TIM_Base_Init(&htim6); HAL_TIM_Base_Start_IT(&htim6);
    HAL_Delay(HAL_MAX_DELAY); uint32_t dcy = DWT->CYCCNT - c0; HAL_TIM_Base_Stop_IT(&htim6); md_arm = 0;
    REPORT(20, "time.delay_max_waits", dcy >= SystemCoreClock / 1000u * 80u && dcy <= SystemCoreClock / 1000u * 400u, "HAL_Delay(HAL_MAX_DELAY) lasted %u cycles (%u ms) until the tick was moved to its end; the old form returned at once", (unsigned)dcy, (unsigned)(dcy / (SystemCoreClock / 1000u))); }

  /* T21 the UART DMA completion interrupt waits a bounded time for the line to go idle (Codex finding 11): with the bound set to 0 the last byte is still in the shifter, so completion is reported as an error (HAL_UART_ERROR_DMA) at once */
  { uint32_t saved = fr_uart_idle_spin; DL_UART_Main_enableLoopbackMode(UC12);
    while (!DL_UART_Main_isRXFIFOEmpty(UC12)) (void)DL_UART_Main_receiveData(UC12);
    static uint8_t b9[4] = { 1, 2, 3, 4 }; err_n = 0; tx_done = 0; huart.ErrorCode = 0; fr_uart_idle_spin = 0;
    HAL_UART_Transmit_DMA(&huart, b9, 4); t0 = HAL_GetTick(); while (!err_n && !tx_done && HAL_GetTick() - t0 < 100) { }
    int got_err = err_n == 1 && tx_done == 0 && (huart.ErrorCode & HAL_UART_ERROR_DMA);
    fr_uart_idle_spin = saved; HAL_Delay(5); while (!DL_UART_Main_isRXFIFOEmpty(UC12)) (void)DL_UART_Main_receiveData(UC12);
    err_n = 0; tx_done = 0; HAL_UART_Transmit_DMA(&huart, b9, 4); t0 = HAL_GetTick(); while (!err_n && !tx_done && HAL_GetTick() - t0 < 100) { }
    DL_UART_Main_disableLoopbackMode(UC12);
    REPORT(21, "uart.dma_idle_wait_bounded", got_err && err_n == 0 && tx_done == 1, "bound 0: error callback %s, ErrorCode %02X; normal bound: completion callback %u, error callbacks %u", got_err ? "yes" : "no", (unsigned)huart.ErrorCode, (unsigned)tx_done, (unsigned)err_n); }
  /* T22 compare-channel interrupts follow the channel asked for (no wire): PWM on channel 3 of TIM1 (TIMA0_0, four compare channels) with Start_IT gives callbacks that report channel 3 and none for channel 1;
     none follow Stop_IT; channel 3 does not exist on TIM6 (TIMG8_0, two compare channels), so Start_IT, Stop_IT, IC config and IC Start_IT return HAL_ERROR and a captured-value read gives 0 */
  { TIM_OC_InitTypeDef oc3 = { TIM_OCMODE_PWM1, 250, TIM_OCPOLARITY_HIGH, TIM_OCNPOLARITY_HIGH, TIM_OCFAST_DISABLE, 0, 0 };
    TIM_IC_InitTypeDef ic3 = { TIM_ICPOLARITY_RISING, TIM_ICSELECTION_DIRECTTI, TIM_ICPSC_DIV1, 0 };
    HAL_TIM_PWM_Init(&htim1); HAL_TIM_PWM_ConfigChannel(&htim1, &oc3, TIM_CHANNEL_3);
    pw_n[1] = pw_n[2] = pw_n[3] = pw_n[4] = 0;
    HAL_StatusTypeDef s_on = HAL_TIM_PWM_Start_IT(&htim1, TIM_CHANNEL_3); HAL_Delay(50);
    uint32_t c3 = pw_n[3], c1 = pw_n[1], c2 = pw_n[2], c4 = pw_n[4];
    HAL_StatusTypeDef s_off = HAL_TIM_PWM_Stop_IT(&htim1, TIM_CHANNEL_3); HAL_Delay(2); pw_n[3] = 0; HAL_Delay(50); uint32_t after = pw_n[3];
    HAL_StatusTypeDef e1 = HAL_TIM_PWM_Start_IT(&htim6, TIM_CHANNEL_3), e2 = HAL_TIM_PWM_Stop_IT(&htim6, TIM_CHANNEL_3), e3 = HAL_TIM_IC_ConfigChannel(&htim6, &ic3, TIM_CHANNEL_3), e4 = HAL_TIM_IC_Start_IT(&htim6, TIM_CHANNEL_3);
    uint32_t rd = HAL_TIM_ReadCapturedValue(&htim6, TIM_CHANNEL_3);
    REPORT(22, "tim.channel_irq_follows_channel", s_on == HAL_OK && s_off == HAL_OK && c3 >= 25 && c1 == 0 && c2 == 0 && c4 == 0 && after == 0 && e1 == HAL_ERROR && e2 == HAL_ERROR && e3 == HAL_ERROR && e4 == HAL_ERROR && rd == 0,
           "channel 3 callbacks in 50 ms: %u (channel 1: %u, 2: %u, 4: %u); after Stop_IT: %u; missing channel 3 on TIM6: Start_IT %d, Stop_IT %d, IC config %d, IC Start_IT %d (all must be 1), read %u", (unsigned)c3, (unsigned)c1, (unsigned)c2, (unsigned)c4, (unsigned)after, (int)e1, (int)e2, (int)e3, (int)e4, (unsigned)rd); }
  out("DONE\r\n"); fr_done = 0xD0D0D0D0u;
  for (;;) { HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_27); HAL_Delay(500); }
}

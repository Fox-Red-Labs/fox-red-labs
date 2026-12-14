/* Rows for the G-series core fixes of 2026-12-08 (LP-MSPM0G3519 and LP-MSPM0G5187). Needs no wires. One line per row: "G<n> <row> PASS|FAIL <detail>".
 * Each row fails on the code before its fix (the layer as merged on 2026-12-08), and is written against ST's names only.
 * Build: BOARD=mspm0g5187|mspm0g3519 build.sh selftest_gfix boards/<board>/selftest.syscfg test/selftest_gfix.c -DUSE_HAL_DRIVER
 * Reference time: TIMG0 from LFCLK (30.5 us a count), as in selftest_clock.c. */
#include <stdio.h>
#include "ti_msp_dl_config.h"

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static char line[260];
#define REPORT(n, row, ok, ...) do { int ok_ = (int)(ok), l = snprintf(line, sizeof line, "G%d %s %s ", n, row, ok_ == 2 ? "SKIP" : ok_ ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)
#define NEAR(v, ref, pct) ((uint64_t)(v) * 100u >= (uint64_t)(ref) * (100u - (pct)) && (uint64_t)(v) * 100u <= (uint64_t)(ref) * (100u + (pct)))

static void ref_start(void) {
  DL_Timer_reset(TIMG0); DL_Timer_enablePower(TIMG0); delay_cycles(64);
  DL_Timer_ClockConfig cc = { .clockSel = DL_TIMER_CLOCK_LFCLK, .divideRatio = DL_TIMER_CLOCK_DIVIDE_1, .prescale = 0 };
  DL_Timer_setClockConfig(TIMG0, &cc);
  DL_Timer_TimerConfig tc = { .timerMode = DL_TIMER_TIMER_MODE_PERIODIC, .period = 0xFFFF, .startTimer = DL_TIMER_START };
  DL_Timer_initTimerMode(TIMG0, &tc); DL_Timer_enableClock(TIMG0);
}
static uint32_t ref_now(void) { return (0xFFFFu - DL_Timer_getTimerCount(TIMG0)) & 0xFFFFu; }
static uint32_t ref_us(uint32_t a, uint32_t b) { return (uint32_t)((((b - a) & 0xFFFFu) * 1000000ull) / 32768u); }

/* HAL_GetTick with an escape hatch, so that HAL_Delay(HAL_MAX_DELAY) can be observed to wait (and then be let out) without waiting 49 days */
static volatile int g_arm, g_first_set; static volatile uint32_t g_first;
uint32_t HAL_GetTick(void) {
  if (g_arm) {
    if (!g_first_set) { g_first = uwTick; g_first_set = 1; return g_first; }
    if ((uint32_t)(uwTick - g_first) >= 60u) return g_first - 1u;          /* 60 ms in: now the elapsed time reads as HAL_MAX_DELAY */
  }
  return uwTick;
}

static volatile int dma_cb_n;
static void dma_cb(DMA_HandleTypeDef *h) { (void)h; dma_cb_n++; }
static uint8_t src[64], dst[64];

int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart); ref_start();
  out("\r\nBOOT stm32-hal-gfix\r\n");

  /* G1 HAL_SetTickFreq: ST's 10 means a 10 ms tick; HAL_Delay(100) waits 110 ms (one tick more). Before the fix the 1 ms timebase added 10 each time and the delay ended after 11 ms. A value ST does not have is refused. */
  { HAL_StatusTypeDef s10 = HAL_SetTickFreq(10), sbad = HAL_SetTickFreq(3);
    uint32_t a = ref_now(); HAL_Delay(100); uint32_t us = ref_us(a, ref_now());
    HAL_StatusTypeDef s1 = HAL_SetTickFreq(1); uint32_t b = ref_now(); HAL_Delay(100); uint32_t us1 = ref_us(b, ref_now());
    REPORT(1, "tick_freq", s10 == HAL_OK && sbad == HAL_ERROR && s1 == HAL_OK && NEAR(us, 110000u, 12) && NEAR(us1, 101000u, 5) && HAL_GetTickFreq() == 1u,
           "at 10: HAL_Delay(100) took %u us (expect about 110000); 3 refused %d; back at 1: %u us (expect about 101000)", (unsigned)us, (int)sbad, (unsigned)us1); }

  /* G2 HAL_Delay(HAL_MAX_DELAY) is the longest wait, not none (ms + 1 wrapped to 0): it must still be waiting after 40 ms, and leave when the escape in HAL_GetTick lets it out at 60 ms */
  { g_first_set = 0; g_arm = 1; uint32_t a = ref_now(); HAL_Delay(HAL_MAX_DELAY); uint32_t us = ref_us(a, ref_now()); g_arm = 0;
    REPORT(2, "delay_max", us >= 55000u && us < 90000u, "HAL_Delay(HAL_MAX_DELAY) returned after %u us (the escape opens at 60000)", (unsigned)us); }

  /* G3 a polled DMA copy (HAL_DMA_Start) raises no completion callback; the interrupt form (HAL_DMA_Start_IT) raises exactly one */
  { static DMA_HandleTypeDef hd; hd = (DMA_HandleTypeDef){ .Instance = DMA1_Channel1, .Init = { .Direction = DMA_MEMORY_TO_MEMORY, .PeriphInc = DMA_PINC_ENABLE, .MemInc = DMA_MINC_ENABLE, .PeriphDataAlignment = DMA_PDATAALIGN_BYTE, .MemDataAlignment = DMA_MDATAALIGN_BYTE, .Mode = DMA_NORMAL, .Priority = DMA_PRIORITY_LOW } };
    HAL_DMA_Init(&hd); hd.XferCpltCallback = dma_cb;
    for (unsigned i = 0; i < sizeof src; i++) { src[i] = (uint8_t)(i * 7u + 1u); dst[i] = 0; }
    dma_cb_n = 0; HAL_StatusTypeDef s = HAL_DMA_Start(&hd, (uint32_t)src, (uint32_t)dst, sizeof src); HAL_StatusTypeDef p = HAL_DMA_PollForTransfer(&hd, HAL_DMA_FULL_TRANSFER, 100);
    int same = memcmp(src, dst, sizeof src) == 0, polled_cb = dma_cb_n;
    memset(dst, 0, sizeof dst); dma_cb_n = 0; HAL_StatusTypeDef s2 = HAL_DMA_Start_IT(&hd, (uint32_t)src, (uint32_t)dst, sizeof src); uint32_t t0 = HAL_GetTick(); while (dma_cb_n == 0 && HAL_GetTick() - t0 < 100u) { }
    int same2 = memcmp(src, dst, sizeof src) == 0;
    REPORT(3, "dma_poll_vs_it", s == HAL_OK && p == HAL_OK && same && polled_cb == 0 && s2 == HAL_OK && same2 && dma_cb_n == 1,
           "polled: start %d, poll %d, copy equal %d, callbacks %d (expect 0); interrupt form: start %d, copy equal %d, callbacks %d (expect 1)", (int)s, (int)p, same, polled_cb, (int)s2, same2, dma_cb_n); }

  /* G4 HAL_ADC_Start_DMA with more samples than ranks (or none configured) is refused instead of reporting a completion with the buffer untouched */
  { static ADC_HandleTypeDef ha = { .Instance = ADC1 }; static uint32_t buf[8];
    HAL_ADC_Init(&ha);
    HAL_StatusTypeDef r0 = HAL_ADC_Start_DMA(&ha, buf, 8);                 /* no rank configured yet */
    ADC_ChannelConfTypeDef cc = { ADC_CHANNEL_0, 1, ADC_SAMPLETIME_DEFAULT }; HAL_ADC_ConfigChannel(&ha, &cc);
    ADC_ChannelConfTypeDef c2 = { ADC_CHANNEL_1, 2, ADC_SAMPLETIME_DEFAULT }; HAL_ADC_ConfigChannel(&ha, &c2);
    HAL_StatusTypeDef r1 = HAL_ADC_Start_DMA(&ha, buf, 8);                 /* two ranks, eight asked (one pass gives two) */
    HAL_ADC_Stop_DMA(&ha);
    REPORT(4, "adc_dma_length", r0 == HAL_ERROR && r1 == HAL_ERROR, "no rank, 8 samples: %d; two ranks, 8 samples: %d (1 is HAL_ERROR)", (int)r0, (int)r1); }

  /* G5 HAL_I2C_IsDeviceReady probes with the address alone and gives up at once when nothing answers: HAL_ERROR within the 20 ms asked, no hang (nothing is wired) */
  { static I2C_HandleTypeDef hi = { .Instance = I2C1, .Init = { 100000, 0, 0, I2C_ADDRESSINGMODE_7BIT } };
    HAL_I2C_Init(&hi); uint32_t a = ref_now(); HAL_StatusTypeDef r = HAL_I2C_IsDeviceReady(&hi, 0x50u << 1, 2, 20); uint32_t us = ref_us(a, ref_now());
    REPORT(5, "i2c_is_device_ready", r == HAL_ERROR && us < 60000u, "no device at 0x50: %d (1 is HAL_ERROR) in %u us", (int)r, (unsigned)us); }

  /* G6 a blocking transmit returns HAL_OK only after the end-of-transmission flag: 40 bytes at 9600 baud (internal loopback) take the wire time, 41.7 ms */
  { UART_HandleTypeDef h = huart; h.Init.BaudRate = 9600; static uint8_t b[40]; memset(b, 0x55, sizeof b);
    HAL_UART_Init(&h); DL_UART_Main_enableLoopbackMode(FR_DLUART(FR_UART0));
    uint32_t a = ref_now(); HAL_StatusTypeDef r = HAL_UART_Transmit(&h, b, sizeof b, 1000); uint32_t us = ref_us(a, ref_now());
    while (!DL_UART_Main_isRXFIFOEmpty(FR_DLUART(FR_UART0))) (void)DL_UART_Main_receiveData(FR_DLUART(FR_UART0));
    DL_UART_Main_disableLoopbackMode(FR_DLUART(FR_UART0)); HAL_UART_Init(&huart);
    REPORT(6, "uart_transmit_eot", r == HAL_OK && NEAR(us, 41667u, 8), "40 bytes at 9600 baud: %d, %u us (wire time 41667)", (int)r, (unsigned)us); }

  /* G7 LL_EXTI keeps the port ST asked for, per line: PORTA line 3 arms GPIOA pin 3 (and not GPIOB), PORTB line 4 arms GPIOB pin 4 */
  { LL_EXTI_InitTypeDef e;
    LL_EXTI_SetEXTISource(LL_EXTI_CONFIG_PORTA, LL_EXTI_CONFIG_LINE3); LL_EXTI_StructInit(&e); e.Line_0_31 = LL_EXTI_LINE_3; e.LineCommand = ENABLE; e.Trigger = LL_EXTI_TRIGGER_FALLING; LL_EXTI_Init(&e);
    LL_EXTI_SetEXTISource(LL_EXTI_CONFIG_PORTB, LL_EXTI_CONFIG_LINE4); e.Line_0_31 = LL_EXTI_LINE_4; LL_EXTI_Init(&e);
    int a3 = (GPIOA->CPU_INT.IMASK >> 3) & 1u, b3 = (GPIOB->CPU_INT.IMASK >> 3) & 1u, b4 = (GPIOB->CPU_INT.IMASK >> 4) & 1u, a4 = (GPIOA->CPU_INT.IMASK >> 4) & 1u;
    REPORT(7, "ll_exti_port", a3 == 1 && b3 == 0 && b4 == 1 && a4 == 0, "line 3 on A: GPIOA %d GPIOB %d; line 4 on B: GPIOB %d GPIOA %d (expect 1 0 1 0)", a3, b3, b4, a4); }

#ifdef __MSPM0G3519__
  /* G8 the G3519 pin table: PB28 to PB31 exist on this chip and HAL_GPIO_Init must configure them (the G3507 table has none of them) */
  { GPIO_InitTypeDef g = { GPIO_PIN_28 | GPIO_PIN_29 | GPIO_PIN_30 | GPIO_PIN_31, GPIO_MODE_OUTPUT_PP, GPIO_NOPULL, GPIO_SPEED_FREQ_LOW, 0 };
    HAL_GPIO_Init(GPIOB, &g); uint32_t oe = GPIOB->DOE31_0 >> 28;
    REPORT(8, "g3519_pin_table", oe == 0xFu, "PB28 to PB31 output-enable bits after HAL_GPIO_Init: 0x%x (expect 0xf)", (unsigned)oe); }
#endif

  out("DONE\r\n");
  for (;;) { HAL_Delay(1000); }
}

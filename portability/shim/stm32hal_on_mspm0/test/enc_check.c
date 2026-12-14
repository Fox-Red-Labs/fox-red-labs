/* Check: encoder mode on a quadrature timer (ST's HAL_TIM_Encoder_Init and _Start, __HAL_TIM_GET_COUNTER, __HAL_TIM_SET_COUNTER, __HAL_TIM_IS_TIM_COUNTING_DOWN, the update callback).
   Two jumper wires, no instrument: output pad A to the timer's CCP0 pad and output pad B to its CCP1 pad. The program drives quadrature steps on the two outputs.
     LP-MSPM0L2228: PA12 -> PA29 and PA13 -> PA30 (ST TIM2 is TIMG8; the program muxes PA29 and PA30 as TIMG8 CCP0 and CCP1 itself, no pin map)
     LP-MSPM0G3507: PA12 -> PA29 and PA13 -> PA30 (TIMG8 through test/enc_pinmap_g3507/st_pinmap.h, ST TIM3; the layer muxes the pads from the route; no update callbacks: TIMG8's
                    vector is the LPTIM1 one)
     LP-MSPM0G3519: PA12 -> PB29 and PA13 -> PB30 (TIMG9 through test/enc_pinmap_g3519/st_pinmap.h, ST TIM3)
   Confirm each pad on the LaunchPad header (user guide) before wiring. The pads are named from the device headers, not from a board picture.
   E1 init and start return HAL_OK, the counter reads 0. E2 100 forward cycles (A leads B, four output steps a cycle, 50 us a step): the count must be 400 (ST's TI12 value); the count per
   cycle the chip made is printed. E3 100 reverse cycles: the count is back at 0, __HAL_TIM_IS_TIM_COUNTING_DOWN reads 1 after a reverse step and 0 after a forward one.
   E4 ARR 99, 30 forward cycles: the count is (30 x counts per cycle) mod 100, and the update callbacks equal the wraps (where the vector exists; reported as the number of callbacks).
   E5 TI1 mode and TI2 mode: counts per cycle (reported; pass when the number is 2 or 4). E6 __HAL_TIM_SET_COUNTER(50) on a running encoder reads 50, one forward cycle later 50 + counts per cycle.
   E7 an ST timer with no quadrature interface returns HAL_ERROR from HAL_TIM_Encoder_Init.
   Each line is "ENC Cn <name> PASS|FAIL <numbers>"; "ENC DONE pass=<n> fail=<n>" ends a round. Expectation: port/EXPECTATION-encoder-injected-2026-12-11.txt
   Build: examples/run_enc.sh <board> */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#if defined(__MSPM0L2228__)
#define ENC_TIM TIM2
#define ENC_PIN_A GPIO_PIN_12
#define ENC_PIN_B GPIO_PIN_13
#define ENC_CALLBACKS 1
#elif defined(__MSPM0G3519__)
#define ENC_TIM TIM3
#define ENC_PIN_A GPIO_PIN_12
#define ENC_PIN_B GPIO_PIN_13
#define ENC_CALLBACKS 1
#else
#define ENC_TIM TIM3
#define ENC_PIN_A GPIO_PIN_12
#define ENC_PIN_B GPIO_PIN_13
#define ENC_CALLBACKS 0
#endif
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static TIM_HandleTypeDef henc;
static volatile uint32_t upd_n;
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { (void)h; upd_n++; }
void HAL_TIM_Encoder_MspInit(TIM_HandleTypeDef *h) {
  (void)h;
#if defined(__MSPM0L2228__)          /* no pin map: the pads are the program's */
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM4, IOMUX_PINCM4_PF_TIMG8_CCP0);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM5, IOMUX_PINCM5_PF_TIMG8_CCP1);
#endif
}
static int npass, nfail;
static void say(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void rep(int n, const char *name, int ok, unsigned a, unsigned b) {
  char l[96]; snprintf(l, sizeof l, "ENC C%d %s %s %u %u\r\n", n, name, ok ? "PASS" : "FAIL", a, b); say(l); if (ok) npass++; else nfail++;
}
static void out(int a, int b) {
  HAL_GPIO_WritePin(GPIOA, ENC_PIN_A, a ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(GPIOA, ENC_PIN_B, b ? GPIO_PIN_SET : GPIO_PIN_RESET);
  delay_cycles(FR_CPUCLK_HZ / 20000u);                       /* 50 us a step */
}
/* forward: A leads B, 00 10 11 01 00; reverse: B leads A, 00 01 11 10 00. The outputs rest at 00. */
static void cycles(unsigned n, int fwd) {
  static const unsigned char f[4][2] = { {1,0}, {1,1}, {0,1}, {0,0} }, r[4][2] = { {0,1}, {1,1}, {1,0}, {0,0} };
  while (n--) for (int k = 0; k < 4; k++) out(fwd ? f[k][0] : r[k][0], fwd ? f[k][1] : r[k][1]);
}
static HAL_StatusTypeDef enc_up(uint32_t mode, uint32_t arr) {
  TIM_Encoder_InitTypeDef c = { .EncoderMode = mode, .IC1Polarity = TIM_ICPOLARITY_RISING, .IC1Selection = TIM_ICSELECTION_DIRECTTI, .IC1Prescaler = TIM_ICPSC_DIV1, .IC1Filter = 0,
                                .IC2Polarity = TIM_ICPOLARITY_RISING, .IC2Selection = TIM_ICSELECTION_DIRECTTI, .IC2Prescaler = TIM_ICPSC_DIV1, .IC2Filter = 0 };
  HAL_TIM_Encoder_Stop(&henc, TIM_CHANNEL_ALL);
  henc = (TIM_HandleTypeDef){ .Instance = ENC_TIM };
  henc.Init.Prescaler = 0; henc.Init.CounterMode = TIM_COUNTERMODE_UP; henc.Init.Period = arr; henc.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
  if (HAL_TIM_Encoder_Init(&henc, &c) != HAL_OK) return HAL_ERROR;
#if ENC_CALLBACKS
  return HAL_TIM_Encoder_Start_IT(&henc, TIM_CHANNEL_ALL);
#else
  return HAL_TIM_Encoder_Start(&henc, TIM_CHANNEL_ALL);
#endif
}
/* counts per cycle the chip made for 100 forward cycles in this mode (0 when the counter is not at 400 or 200) */
static unsigned cpc(uint32_t mode) {
  if (enc_up(mode, 65535u) != HAL_OK) return 0;
  __HAL_TIM_SET_COUNTER(&henc, 0);
  cycles(100, 1);
  unsigned n = (unsigned)__HAL_TIM_GET_COUNTER(&henc);
  cycles(100, 0);
  return n;
}
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  GPIO_InitTypeDef g = { .Pin = ENC_PIN_A | ENC_PIN_B, .Mode = GPIO_MODE_OUTPUT_PP, .Pull = GPIO_NOPULL, .Speed = GPIO_SPEED_FREQ_LOW };
  HAL_GPIO_Init(GPIOA, &g);
  for (;;) {
    unsigned n, per, ok;
    npass = nfail = 0; HAL_Delay(20);
    out(0, 0);
    /* E1 */
    ok = enc_up(TIM_ENCODERMODE_TI12, 65535u) == HAL_OK;
    n = (unsigned)__HAL_TIM_GET_COUNTER(&henc);
    rep(1, "init_start", ok && n == 0, ok, n);
    /* E2 */
    __HAL_TIM_SET_COUNTER(&henc, 0);
    cycles(100, 1);
    n = (unsigned)__HAL_TIM_GET_COUNTER(&henc); per = n / 100u;
    { char l[64]; snprintf(l, sizeof l, "ENC counts_per_cycle_ti12 %u (count %u)\r\n", per, n); say(l); }
    rep(2, "forward_400", n == 400u, n, 0);
    /* E3 */
    cycles(1, 0); ok = __HAL_TIM_IS_TIM_COUNTING_DOWN(&henc) != 0;
    cycles(1, 1); ok = ok && __HAL_TIM_IS_TIM_COUNTING_DOWN(&henc) == 0;
    cycles(99, 0); n = (unsigned)__HAL_TIM_GET_COUNTER(&henc);
    rep(3, "reverse_zero_and_dir", ok && n == 0u, ok, n);
    /* E4 */
    ok = enc_up(TIM_ENCODERMODE_TI12, 99u) == HAL_OK; upd_n = 0;
    __HAL_TIM_SET_COUNTER(&henc, 0);
    cycles(30, 1);
    n = (unsigned)__HAL_TIM_GET_COUNTER(&henc);
    { unsigned total = 30u * (per ? per : 4u), want = total % 100u, wraps = total / 100u;
      rep(4, "arr_99_wrap", ok && n == want, n, want);
#if ENC_CALLBACKS
      rep(4, "update_callbacks", upd_n == wraps, (unsigned)upd_n, wraps);
#else
      { char l[64]; snprintf(l, sizeof l, "ENC C4 update_callbacks SKIP no vector %u %u\r\n", (unsigned)upd_n, wraps); say(l); }
#endif
    }
    /* E5 */
    { unsigned a = cpc(TIM_ENCODERMODE_TI1), b = cpc(TIM_ENCODERMODE_TI2);
      char l[72]; snprintf(l, sizeof l, "ENC counts_per_100_cycles ti1 %u ti2 %u\r\n", a, b); say(l);
      rep(5, "ti1_ti2_counts", (a == 200u || a == 400u) && (b == 200u || b == 400u), a, b); }
    /* E6 */
    ok = enc_up(TIM_ENCODERMODE_TI12, 65535u) == HAL_OK;
    __HAL_TIM_SET_COUNTER(&henc, 50);
    n = (unsigned)__HAL_TIM_GET_COUNTER(&henc);
    cycles(1, 1);
    { unsigned m = (unsigned)__HAL_TIM_GET_COUNTER(&henc);
      rep(6, "set_counter_running", ok && n == 50u && m == 50u + (per ? per : 4u), n, m); }
    cycles(1, 0);
    /* E7 */
    { TIM_Encoder_InitTypeDef c = { .EncoderMode = TIM_ENCODERMODE_TI12, .IC1Selection = TIM_ICSELECTION_DIRECTTI, .IC2Selection = TIM_ICSELECTION_DIRECTTI };
      TIM_HandleTypeDef h2 = { .Instance = TIM1 }; h2.Init.Period = 1000;
      rep(7, "no_qei_timer_refused", HAL_TIM_Encoder_Init(&h2, &c) == HAL_ERROR, 0, 0); }
    HAL_TIM_Encoder_Stop(&henc, TIM_CHANNEL_ALL);
    { char l[64]; snprintf(l, sizeof l, "ENC DONE pass=%d fail=%d\r\n", npass, nfail); say(l); }
    HAL_Delay(2000);
  }
}

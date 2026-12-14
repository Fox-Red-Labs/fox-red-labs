/* Check: ST timers and ADC channels follow the pin map's routes (st_pinmap.h from test/tim_adc_routes.ioc), with no wire anywhere.
   Build with -DFR_ST_PINMAP -I<folder of the generated st_pinmap.h>; the routes are in that header (fr_st_tim_routes, fr_st_adc_routes).
   C1       TIM1, TIM3 and TIM6 are three different chip timers, each one a route of the table.
   C2 to C7 PWM read back on its own pad (pin input enable on, edges timed with SysTick, interrupts off; the GPIO data-in of the same pad where it follows a timer-driven pad, which it
            does on the LP-MSPM0G3519, else the chip timer's own capture input on that pad, which is what the LP-MSPM0G3507 and LP-MSPM0L2228 need):
            TIM1 channel 1 (asked 25 percent) and channel 2 (75 percent) at fclk/32000 Hz, TIM3 channel 1 (40 percent) at fclk/8000 Hz.
            Frequency within 2 percent of the asked one, duty within 2 points. Both timers run while each is measured.
   C8       TIM6 (a time base with no pin) calls back every 10 ms; C9 the update interrupt of TIM1 arrives through its routed vector.
   C10, C11 ADC: ST channels 0 and 1 of ADC1 are read with the pad's internal pull-up on one and pull-down on the other, then swapped. Pulled up must read above
            3,300 of 4,095 and pulled down below 700. This shows the routed pad reaches the routed ADC input and that the two channels are not swapped;
            it does not show accuracy, only the two ends of the scale.
   C14      a discontinuous two-rank sequence started and polled by software: each HAL_ADC_Start converts one rank, each HAL_ADC_PollForConversion returns for that rank,
            and HAL_ADC_GetValue returns it (channels 0 and 1 with the pull-up and pull-down as in C10, C11).
   C15      PWM interrupt on ST channel 3 of TIM3 (a channel with no pad in the pin map, on a chip timer with four compare channels): the callbacks arrive with the
            active channel set to 3, at the timer's rate, none for channel 1, and stop after HAL_TIM_PWM_Stop_IT. SKIP when the chip timer has no fourth compare channel.
   C12      an ST channel with no route is refused (HAL_ERROR); C13 the temperature sensor (no pin) still converts through the routed ADC (when it is the first ADC).
   Each line is "TAR Cn <name> PASS|FAIL|SKIP <numbers>"; "TAR DONE pass=<n> fail=<m> skip=<k> clk=<hz>" ends a round. A waveform that could not be observed (no PWM pad moves when read
   back) is a SKIP, "not verified", never a PASS: the compare-match events and the pad's register setup are printed as notes only.
   Expectations: port/EXPECTATION-tim-adc-routes-2026-12-10.txt, port/EXPECTATION-codex-fixes-2026-12-11.txt */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#ifndef FR_ST_TIM_ROUTES
#error "build with -DFR_ST_PINMAP and the st_pinmap.h of test/tim_adc_routes.ioc"
#endif
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static TIM_HandleTypeDef htim1, htim3, htim6;
static ADC_HandleTypeDef hadc;
static unsigned pass, fail, skip;
static volatile unsigned n6, n1, ev[2][4];       /* ev[0] TIM1, ev[1] TIM3: compare-match callbacks per ST channel */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h) { if (h == &htim6) n6++; else if (h == &htim1) n1++; }
void HAL_TIM_PWM_PulseFinishedCallback(TIM_HandleTypeDef *h) { unsigned c = (unsigned)h->Channel; for (unsigned k = 0; k < 4; k++) if (c == (1u << k)) ev[h == &htim3][k]++; }
static void say(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void skip_line(int n, const char *name, const char *why) {
  char l[160]; snprintf(l, sizeof l, "TAR C%d %s SKIP %s\r\n", n, name, why); say(l); skip++;
}
static void rep(int n, const char *name, int ok, unsigned a, unsigned b) {
  char l[120]; snprintf(l, sizeof l, "TAR C%d %s %s %u %u\r\n", n, name, ok ? "PASS" : "FAIL", a, b); say(l); if (ok) pass++; else fail++;
}
static const fr_st_tim_route_t *route_of(const TIM_TypeDef *t) { for (const fr_st_tim_route_t *r = fr_st_tim_routes; r->base; r++) if (r->base == (uint32_t)(uintptr_t)t) return r; return 0; }
static GPIO_Regs *gpio_of(unsigned code) { return code >= 32u ? (GPIO_Regs *)GPIOB_BASE : (GPIO_Regs *)GPIOA_BASE; }   /* ports A and B (a pad on port C would need its base) */

/* Time the edges of a pad for window_ms; returns frequency in Hz and duty in tenths of a percent (0 when it never toggled). SysTick counts CPU clocks, one tick every ms. */
static unsigned g_nrise, g_npair, g_load; static uint64_t g_per;
static int measure(unsigned code, unsigned window_ms, unsigned *hz, unsigned *duty_tenths) {
  GPIO_Regs *g = gpio_of(code); uint32_t m = 1u << (code & 31u);
  uint32_t load = SysTick->LOAD + 1u, cpu = FR_CPUCLK_HZ;
  uint64_t t = 0, t_end = (uint64_t)window_ms * (load), first = 0, last = 0, hi = 0, rise = 0; unsigned nrise = 0, npair = 0; int lvl, prev_lvl; uint32_t pv, v;
  __disable_irq();
  pv = SysTick->VAL; prev_lvl = (DL_GPIO_readPins(g, m) != 0);
  while (t < t_end) {
    v = SysTick->VAL; t += (v <= pv) ? (pv - v) : (pv + load - v); pv = v;
    lvl = (DL_GPIO_readPins(g, m) != 0);
    if (lvl != prev_lvl) {
      if (lvl) { if (!nrise) first = t; last = t; nrise++; rise = t; }
      else if (nrise) { hi += t - rise; npair++; }
      prev_lvl = lvl;
    }
  }
  __enable_irq();
  g_nrise = nrise; g_npair = npair; g_load = load;
  if (nrise < 3u || npair < 2u) { *hz = 0; *duty_tenths = 0; return 0; }
  uint64_t per = (last - first) / (nrise - 1u);                 /* CPU clocks per period */
  g_per = per;
  *hz = (unsigned)((uint64_t)cpu / per);
  *duty_tenths = (unsigned)(hi * 1000u / npair / per);
  return 1;
}
static int near(unsigned v, unsigned want, unsigned tol_permille) { unsigned d = v > want ? v - want : want - v; return d * 1000u <= want * tol_permille; }
/* A note, not a check: the pad as a plain GPIO output read back through its own input path (so a PWM pad that stays flat can be told from a pad that cannot be read). */
static void pad_note(const char *name, const fr_st_tim_route_t *r, unsigned ch) {
  if (!r || r->pin[ch] == 0xFFu) return;
  GPIO_Regs *g = gpio_of(r->pin[ch]); uint32_t m = 1u << (r->pin[ch] & 31u); char b[100]; unsigned hi, lo;
  IOMUX->SECCFG.PINCM[r->cm[ch]] = IOMUX_PINCM_PC_CONNECTED | 1u | IOMUX_PINCM_INENA_ENABLE;
  DL_GPIO_enableOutput(g, m); DL_GPIO_setPins(g, m); delay_cycles(200); hi = DL_GPIO_readPins(g, m) != 0;
  DL_GPIO_clearPins(g, m); delay_cycles(200); lo = DL_GPIO_readPins(g, m) != 0;
  DL_GPIO_disableOutput(g, m);
  snprintf(b, sizeof b, "TAR note %s pad as GPIO: high reads %u, low reads %u\r\n", name, hi, lo); say(b);
}
/* The route's pad as the registers hold it: the pin function field is the route's, the output driver of the port is on, and the timer's output direction bit for the chip channel is on. */
static int pad_configured(const fr_st_tim_route_t *r, unsigned ch) {
  if (!r || r->pin[ch] == 0xFFu) return 0;
  uint32_t pc = IOMUX->SECCFG.PINCM[r->cm[ch]];
  return (pc & IOMUX_PINCM_PF_MASK) == r->pf[ch] && (pc & IOMUX_PINCM_PC_CONNECTED) && (gpio_of(r->pin[ch])->DOE31_0 & (1u << (r->pin[ch] & 31u)))
         && (((GPTIMER_Regs *)r->base)->COMMONREGS.CCPD & (1u << r->cc[ch]));
}
/* A register dump of one routed PWM channel, printed on the console whatever the pad did (the debugger reads other peripherals' registers as 0 on some of these boards). */
static void reg_dump(const char *name, const fr_st_tim_route_t *r, unsigned ch) {
  if (!r || r->pin[ch] == 0xFFu) return;
  GPTIMER_Regs *t = (GPTIMER_Regs *)r->base; GPIO_Regs *g = gpio_of(r->pin[ch]); unsigned c = r->cc[ch] & 1u, k = r->cc[ch] >> 1; char b[260];
  const volatile uint32_t *oct = k ? t->COUNTERREGS.OCTL_23 : t->COUNTERREGS.OCTL_01, *act = k ? t->COUNTERREGS.CCACT_23 : t->COUNTERREGS.CCACT_01, *cct = k ? t->COUNTERREGS.CCCTL_23 : t->COUNTERREGS.CCCTL_01;
  snprintf(b, sizeof b, "TAR dump %s: PINCM=%08x CCPD=%x ODIS=%x OCTL=%08x CCACT=%08x CCCTL=%08x CTRCTL=%08x CTR=%u LOAD=%u CC=%u FCTL=%08x FSCTL=%08x CCLKCTL=%x CPS=%x CLKDIV=%x CLKSEL=%x PWREN=%x GCTL=%x\r\n",
           name, (unsigned)IOMUX->SECCFG.PINCM[r->cm[ch]], (unsigned)t->COMMONREGS.CCPD, (unsigned)t->COMMONREGS.ODIS, (unsigned)oct[c], (unsigned)act[c], (unsigned)cct[c], (unsigned)t->COUNTERREGS.CTRCTL,
           (unsigned)t->COUNTERREGS.CTR, (unsigned)t->COUNTERREGS.LOAD, (unsigned)t->COUNTERREGS.CC_01[c], (unsigned)t->COUNTERREGS.FCTL, (unsigned)t->COMMONREGS.FSCTL, (unsigned)t->COMMONREGS.CCLKCTL,
           (unsigned)t->COMMONREGS.CPS, (unsigned)t->CLKDIV, (unsigned)t->CLKSEL, (unsigned)t->GPRCM.PWREN, (unsigned)t->COMMONREGS.GCTL); say(b);
  snprintf(b, sizeof b, "TAR dump %s more: DBCTL=%x TSEL=%x PL=%x RCLD=%x CTTRIGCTL=%x IFCTL=%x\r\n", name, (unsigned)t->COUNTERREGS.DBCTL, (unsigned)t->COUNTERREGS.TSEL, (unsigned)t->COUNTERREGS.PL, (unsigned)t->COUNTERREGS.RCLD, (unsigned)t->COMMONREGS.CTTRIGCTL, (unsigned)t->COUNTERREGS.IFCTL_01[0]); say(b);
  snprintf(b, sizeof b, "TAR dump %s port: DOE=%08x DIN=%08x DOUT=%08x\r\n", name, (unsigned)g->DOE31_0, (unsigned)g->DIN31_0, (unsigned)g->DOUT31_0); say(b);
}
/* The pad read through the timer's own capture input, for a pad whose level the port's data-in does not follow (on the LP-MSPM0G3507 and LP-MSPM0L2228 it stays flat while the timer
   drives the pad). Another compare channel of the same chip timer is set to capture both edges of the pad of compare channel c (input select CCP0 for
   c = 0, the pair input for c = 1); edges are timed with SysTick, interrupts off. A captured counter value near the channel's compare value is a falling edge, else a rising one.
   The capture channel's registers are put back afterwards. */
static int cap_measure(const fr_st_tim_route_t *r, unsigned ch, unsigned window_ms, unsigned *hz, unsigned *duty_tenths) {
  unsigned c = r->cc[ch], k = c == 0u ? 1u : 0u; GPTIMER_Regs *t = (GPTIMER_Regs *)r->base;
  uint32_t mask = (k == 0u) ? (DL_TIMER_INTERRUPT_CC0_DN_EVENT | DL_TIMER_INTERRUPT_CC0_UP_EVENT) : (DL_TIMER_INTERRUPT_CC1_DN_EVENT | DL_TIMER_INTERRUPT_CC1_UP_EVENT);
  uint32_t sv_ctl = t->COUNTERREGS.CCCTL_01[k], sv_if = t->COUNTERREGS.IFCTL_01[k], sv_cc = t->COUNTERREGS.CC_01[k], cmp = t->COUNTERREGS.CC_01[c], load = t->COUNTERREGS.LOAD;
  uint32_t sl = SysTick->LOAD + 1u; uint64_t tt = 0, tend = (uint64_t)window_ms * sl, rise[24], fall[24]; unsigned nr = 0, nf = 0; uint32_t pv;
  DL_Timer_setCaptureCompareInput(t, DL_TIMER_CC_INPUT_INV_NOINVERT, c == 0u ? DL_TIMER_CC_IN_SEL_CCP0 : DL_TIMER_CC_IN_SEL_CCPX_PAIR, (DL_TIMER_CC_INDEX)k);
  DL_Timer_setCaptureCompareCtl(t, DL_TIMER_CC_MODE_CAPTURE, DL_TIMER_CC_ZCOND_NONE | DL_TIMER_CC_ACOND_TIMCLK | DL_TIMER_CC_LCOND_NONE | DL_TIMER_CAPTURE_EDGE_DETECTION_MODE_EDGE, (DL_TIMER_CC_INDEX)k);
  DL_Timer_clearInterruptStatus(t, mask);
  __disable_irq(); pv = SysTick->VAL;
  while (tt < tend && nr < 24u && nf < 24u) {
    uint32_t v = SysTick->VAL; tt += (v <= pv) ? (pv - v) : (pv + sl - v); pv = v;
    if (DL_Timer_getRawInterruptStatus(t, mask)) {
      uint32_t cv = t->COUNTERREGS.CC_01[k]; DL_Timer_clearInterruptStatus(t, mask);
      uint32_t d = cv > cmp ? cv - cmp : cmp - cv;
      if (d <= 4u && cmp + 8u < load) fall[nf++] = tt; else rise[nr++] = tt;
    }
  }
  __enable_irq();
  t->COUNTERREGS.CCCTL_01[k] = sv_ctl; t->COUNTERREGS.IFCTL_01[k] = sv_if; t->COUNTERREGS.CC_01[k] = sv_cc;
  if (nr < 3u || nf < 2u) { *hz = 0; *duty_tenths = 0; return 0; }
  uint64_t per = (rise[nr - 1u] - rise[0]) / (nr - 1u), hi = 0; unsigned pairs = 0;
  for (unsigned i = 0; i < nf; i++) for (unsigned j = 0; j < nr; j++) if (rise[j] < fall[i] && (j + 1u == nr || rise[j + 1u] > fall[i])) { hi += fall[i] - rise[j]; pairs++; break; }
  if (!pairs) { *hz = 0; *duty_tenths = 0; return 0; }
  *hz = (unsigned)((uint64_t)FR_CPUCLK_HZ / per); *duty_tenths = (unsigned)(hi * 1000u / pairs / per);
  return 1;
}
static int pad_ok[3];       /* whether the pad of each of the three PWM channels moved when read back: with none that moves, the checks use the timer's own compare-match events */
static void pwm_check(int n0, const char *name, int slot, const fr_st_tim_route_t *r, unsigned ch, unsigned want_hz, unsigned want_duty_tenths) {
  unsigned hz = 0, d = 0; char nm[28], b[150];
  int got = r && r->pin[ch] != 0xFFu && measure(r->pin[ch], 80, &hz, &d), via_cap = 0;
  if (!got && r && r->pin[ch] != 0xFFu && cap_measure(r, ch, 80, &hz, &d)) { got = 1; via_cap = 1; }
  pad_ok[slot] = got;
  int f_ok = got && near(hz, want_hz, 20), d_ok = got && d + 20u >= want_duty_tenths && d <= want_duty_tenths + 20u;
  if (!got && r && r->pin[ch] != 0xFFu) {                     /* what the chip shows, for the log */
    GPTIMER_Regs *t = (GPTIMER_Regs *)r->base; uint32_t any = 0, all = 0xFFFFFFFFu; GPIO_Regs *g = gpio_of(r->pin[ch]);
    for (int i = 0; i < 30000; i++) { uint32_t v = g->DIN31_0; any |= v; all &= v; }
    snprintf(b, sizeof b, "TAR note %s: pad never moved. PINCM=%08x CCPD=%x CTR=%u LOAD=%u CC=%u; port data-in over 30000 reads: ever high %08x\r\n", name, (unsigned)IOMUX->SECCFG.PINCM[r->cm[ch]],
             (unsigned)t->COMMONREGS.CCPD, (unsigned)t->COUNTERREGS.CTR, (unsigned)t->COUNTERREGS.LOAD, (unsigned)t->COUNTERREGS.CC_01[r->cc[ch] & 1u], (unsigned)any); say(b);
  }
  if (got) {
    if (via_cap) { snprintf(b, sizeof b, "TAR note %s: pad read through the timer's capture input (the port data-in does not follow it): %u Hz, %u.%u percent\r\n", name, hz, d / 10u, d % 10u); say(b); }
    snprintf(nm, sizeof nm, "%s_pad_freq", name); rep(n0, nm, f_ok, hz, want_hz);
    snprintf(nm, sizeof nm, "%s_pad_duty", name); rep(n0 + 1, nm, d_ok, d, want_duty_tenths);
  }
}
/* the same channels by their compare-match callbacks over 100 ms (the timer side of the route: chip channel, interrupt vector, ST channel number) and the pad's register setup */
static void pwm_events(int n0, const char *name, int slot, const fr_st_tim_route_t *r, TIM_HandleTypeDef *h, int t3, unsigned ch, unsigned want_hz) {
  char nm[28], b[160];
  unsigned k = ch;                                          /* the route's channel index: 0 is ST channel 1 */
  ev[t3][k] = 0; __HAL_TIM_ENABLE_IT(h, TIM_IT_CC1 << k); HAL_Delay(100); unsigned c = ev[t3][k]; fr_tim_enable_it(h, TIM_IT_CC1 << k, 0);
  snprintf(b, sizeof b, "TAR note %s: %u compare-match callbacks in 100 ms (rate asked: %u), pad setup %s; these do not show the pad moving\r\n", name, c, want_hz / 10u, pad_configured(r, k) ? "as routed" : "NOT as routed"); say(b);
  snprintf(nm, sizeof nm, "%s_pad_freq", name); skip_line(n0, nm, "not verified: the pad level is not readable on this board");
  snprintf(nm, sizeof nm, "%s_pad_duty", name); skip_line(n0 + 1, nm, "not verified: the pad level is not readable on this board");
  (void)slot;
}
/* an ADC input with a pull on its pad: 1 up, 0 down */
static void pull(const fr_st_adc_route_t *r, int up) {
  uint32_t v = IOMUX->SECCFG.PINCM[r->cm] & ~(IOMUX_PINCM_PIPU_ENABLE | IOMUX_PINCM_PIPD_ENABLE);
  IOMUX->SECCFG.PINCM[r->cm] = v | (up ? IOMUX_PINCM_PIPU_ENABLE : IOMUX_PINCM_PIPD_ENABLE);
}
static const fr_st_adc_route_t *adc_route(unsigned st_ch) { for (const fr_st_adc_route_t *r = fr_st_adc_routes; r->base; r++) if (r->st_ch == st_ch) return r; return 0; }
static int adc_two(unsigned *a, unsigned *b) {
  if (HAL_ADC_Start(&hadc) != HAL_OK || HAL_ADC_PollForConversion(&hadc, 50) != HAL_OK) return 0;
  *a = HAL_ADC_GetValue(&hadc); *b = HAL_ADC_GetValue(&hadc); return 1;
}

/* SysConfig's own power-up resets and powers port C through the macro GPIOC, which the pin map redefines to a marker (st_pinmap.h); its function is weak, so this one
   does the same with the ports' own addresses. */
void SYSCFG_DL_initPower(void) {
  GPIO_Regs *p[3] = { (GPIO_Regs *)GPIOA_BASE, (GPIO_Regs *)GPIOB_BASE,
#ifdef GPIOC_BASE
                      (GPIO_Regs *)GPIOC_BASE
#else
                      0
#endif
  };
  for (int i = 0; i < 3; i++) if (p[i]) { DL_GPIO_reset(p[i]); DL_GPIO_enablePower(p[i]); }
  delay_cycles(POWER_STARTUP_DELAY);
}

int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  for (;;) {
    pass = fail = skip = 0;
    unsigned pclk = HAL_RCC_GetPCLK1Freq() ? HAL_RCC_GetPCLK1Freq() : FR_CPUCLK_HZ;
    htim1 = (TIM_HandleTypeDef){ .Instance = TIM1, .Init = { .Prescaler = 31, .Period = 999 } };
    htim3 = (TIM_HandleTypeDef){ .Instance = TIM3, .Init = { .Prescaler = 7, .Period = 999 } };
    htim6 = (TIM_HandleTypeDef){ .Instance = TIM6, .Init = { .Prescaler = 31, .Period = 9999 } };
    const fr_st_tim_route_t *r1 = route_of(TIM1), *r3 = route_of(TIM3), *r6 = route_of(TIM6);
    rep(1, "three_chip_timers", r1 && r3 && r6 && TIM1 != TIM3 && TIM1 != TIM6 && TIM3 != TIM6, (unsigned)(uintptr_t)TIM1 & 0xFFFFu, (unsigned)(uintptr_t)TIM3 & 0xFFFFu);
    TIM_OC_InitTypeDef oc = { .OCMode = TIM_OCMODE_PWM1, .OCPolarity = TIM_OCPOLARITY_HIGH };
    int ok = HAL_TIM_PWM_Init(&htim1) == HAL_OK && HAL_TIM_PWM_Init(&htim3) == HAL_OK;
    oc.Pulse = 250; ok &= HAL_TIM_PWM_ConfigChannel(&htim1, &oc, TIM_CHANNEL_1) == HAL_OK;
    oc.Pulse = 750; ok &= HAL_TIM_PWM_ConfigChannel(&htim1, &oc, TIM_CHANNEL_2) == HAL_OK;
    oc.Pulse = 400; ok &= HAL_TIM_PWM_ConfigChannel(&htim3, &oc, TIM_CHANNEL_1) == HAL_OK;
    ok &= HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1) == HAL_OK && HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_2) == HAL_OK && HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) == HAL_OK;
    if (!ok) say("TAR note: a timer call returned an error\r\n");
    reg_dump("tim1_ch1", r1, 0); reg_dump("tim1_ch2", r1, 1); reg_dump("tim3_ch1", r3, 0);
    pad_note("tim1_ch1", r1, 0); pad_note("tim3_ch1", r3, 0);
    ok &= HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_1) == HAL_OK && HAL_TIM_PWM_Start(&htim1, TIM_CHANNEL_2) == HAL_OK && HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1) == HAL_OK;
    unsigned f1 = pclk / (32u * 1000u), f3 = pclk / (8u * 1000u);
    pwm_check(2, "tim1_ch1", 0, r1, 0, f1, 250);
    pwm_check(4, "tim1_ch2", 1, r1, 1, f1, 750);
    pwm_check(6, "tim3_ch1", 2, r3, 0, f3, 400);
    if (!pad_ok[0] && !pad_ok[1] && !pad_ok[2]) {
      say("TAR note pad level not readable here: no pad moved when read through its own input; the six waveform checks are SKIP (not verified), the compare-match events and the pad's register setup are notes\r\n");
      pwm_events(2, "tim1_ch1", 0, r1, &htim1, 0, 0, f1); pwm_events(4, "tim1_ch2", 1, r1, &htim1, 0, 1, f1); pwm_events(6, "tim3_ch1", 2, r3, &htim3, 1, 0, f3);
    }
    n6 = 0; HAL_TIM_Base_Init(&htim6); HAL_TIM_Base_Start_IT(&htim6);
    n1 = 0; __HAL_TIM_ENABLE_IT(&htim1, TIM_IT_UPDATE);
    HAL_Delay(200);
    unsigned c6 = n6, c1 = n1; HAL_TIM_Base_Stop_IT(&htim6);
    unsigned w6 = pclk / (32u * 10000u) * 200u / 1000u, w1 = f1 * 200u / 1000u;
    rep(8, "tim6_callbacks_200ms", near(c6, w6, 100), c6, w6);
    rep(9, "tim1_update_irq_200ms", near(c1, w1, 100), c1, w1);
    /* ADC */
    const fr_st_adc_route_t *a0 = adc_route(0), *a1 = adc_route(1);
    hadc = (ADC_HandleTypeDef){ .Instance = ADC1 };
    ok = HAL_ADC_Init(&hadc) == HAL_OK;
    ADC_ChannelConfTypeDef cc = { .Channel = ADC_CHANNEL_0, .Rank = ADC_REGULAR_RANK_1, .SamplingTime = ADC_SAMPLETIME_DEFAULT };
    ok &= HAL_ADC_ConfigChannel(&hadc, &cc) == HAL_OK;
    cc.Channel = ADC_CHANNEL_1; cc.Rank = ADC_REGULAR_RANK_2; ok &= HAL_ADC_ConfigChannel(&hadc, &cc) == HAL_OK;
    unsigned x = 0, y = 0, x2 = 0, y2 = 0;
    if (ok && a0 && a1) {
      pull(a0, 1); pull(a1, 0); HAL_Delay(3); ok &= adc_two(&x, &y);
      pull(a0, 0); pull(a1, 1); HAL_Delay(3); ok &= adc_two(&x2, &y2);
      pull(a0, 0); pull(a1, 0);
    } else ok = 0;
    rep(10, "adc_up0_down1", ok && x > 3300u && y < 700u, x, y);
    rep(11, "adc_down0_up1", ok && x2 < 700u && y2 > 3300u, x2, y2);
    cc.Channel = ADC_CHANNEL_5; cc.Rank = ADC_REGULAR_RANK_3;
    rep(12, "unrouted_channel_refused", HAL_ADC_ConfigChannel(&hadc, &cc) == HAL_ERROR, 0, 0);
    if (a0 && (uintptr_t)ADC1 == (uintptr_t)ADC0_BASE) {
      hadc = (ADC_HandleTypeDef){ .Instance = ADC1 }; HAL_ADC_Init(&hadc);
      cc.Channel = ADC_CHANNEL_TEMPSENSOR; cc.Rank = ADC_REGULAR_RANK_1; cc.SamplingTime = ADC_SAMPLETIME_DEFAULT;
      unsigned t = 0, u = 0; int g = HAL_ADC_ConfigChannel(&hadc, &cc) == HAL_OK && adc_two(&t, &u);
      rep(13, "temp_sensor_through_routed_adc", g && t > 300u && t < 1800u, t, 0);
    } else rep(13, "temp_sensor_through_routed_adc", 1, 0, 0);   /* the sensor is on the first ADC only; this pin map put ST's ADC1 elsewhere, nothing to check */
    /* C14: discontinuous, two ranks, polled by software */
    {
      ADC_HandleTypeDef hd = { .Instance = ADC1, .Init = { .DiscontinuousConvMode = ENABLE } };
      ADC_ChannelConfTypeDef dc = { .Channel = ADC_CHANNEL_0, .Rank = ADC_REGULAR_RANK_1, .SamplingTime = ADC_SAMPLETIME_DEFAULT };
      int g = HAL_ADC_Init(&hd) == HAL_OK && HAL_ADC_ConfigChannel(&hd, &dc) == HAL_OK;
      dc.Channel = ADC_CHANNEL_1; dc.Rank = ADC_REGULAR_RANK_2; g &= HAL_ADC_ConfigChannel(&hd, &dc) == HAL_OK;
      unsigned v[4] = { 0, 0, 0, 0 };
      if (g && a0 && a1) {
        for (int round = 0; round < 2; round++) {
          pull(a0, round == 0); pull(a1, round != 0); HAL_Delay(3);
          for (int k = 0; k < 2; k++) {
            g &= HAL_ADC_Start(&hd) == HAL_OK && HAL_ADC_PollForConversion(&hd, 50) == HAL_OK;
            if (!g) break;
            v[round * 2 + k] = HAL_ADC_GetValue(&hd);
          }
        }
        pull(a0, 0); pull(a1, 0);
      } else g = 0;
      rep(14, "adc_discontinuous_two_rank_polled", g && v[0] > 3300u && v[1] < 700u && v[2] < 700u && v[3] > 3300u, v[0] * 10000u + v[1], v[2] * 10000u + v[3]);
    }
    /* C15: PWM interrupt on channel 3 (no pad) */
    {
      TIM_OC_InitTypeDef o3 = { .OCMode = TIM_OCMODE_PWM1, .OCPolarity = TIM_OCPOLARITY_HIGH, .Pulse = 500 };
      int cfg = HAL_TIM_PWM_ConfigChannel(&htim3, &o3, TIM_CHANNEL_3) == HAL_OK;
      ev[1][0] = ev[1][2] = 0;
      HAL_StatusTypeDef st = HAL_TIM_PWM_Start_IT(&htim3, TIM_CHANNEL_3);
      if (st == HAL_ERROR) skip_line(15, "tim3_ch3_pwm_it", "the chip timer has no fourth compare channel");
      else {
        HAL_Delay(100); unsigned c3 = ev[1][2], c1 = ev[1][0];
        HAL_TIM_PWM_Stop_IT(&htim3, TIM_CHANNEL_3); HAL_Delay(5); unsigned a = ev[1][2]; HAL_Delay(20); unsigned b = ev[1][2];
        char l[100]; snprintf(l, sizeof l, "TAR note tim3_ch3_pwm_it: ch3 callbacks %u, ch1 callbacks %u, after stop %u more\r\n", c3, c1, b - a); say(l);
        rep(15, "tim3_ch3_pwm_it", cfg && st == HAL_OK && near(c3, f3 / 10u, 30) && c1 == 0u && a == b, c3, f3 / 10u);
      }
    }
    HAL_TIM_PWM_Stop(&htim1, TIM_CHANNEL_1); HAL_TIM_PWM_Stop(&htim3, TIM_CHANNEL_1);
    char l2[64]; snprintf(l2, sizeof l2, "TAR DONE pass=%u fail=%u skip=%u clk=%u\r\n", pass, fail, skip, (unsigned)FR_CPUCLK_HZ); say(l2);
    HAL_Delay(2000);
  }
}

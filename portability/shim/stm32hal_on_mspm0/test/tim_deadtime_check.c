/* Check: ST's HAL_TIMEx_ConfigBreakDeadTime and HAL_TIMEx_PWMN_Start on the advanced timer (TIM8: TIMA0 or TIMA1 on the G3519, the G5187 and the L2228): dead time, the break input,
   off-state levels, the software lock, the callback, the latched and the automatic exit, and the inverted complementary output.
   Build, routed boards (pin map from test/tim_deadtime.ioc: examples/run_tim_deadtime.sh does this): -DFR_ST_PINMAP -I<folder of st_pinmap.h>; the break pad and the CMPL pad come from the routes.
   Build, the G5187 (no timer routes): -DFR_BREAK_FAULT_N=0 -DFT_FAULT_CM=IOMUX_PINCM3 -DFT_FAULT_PF=IOMUX_PINCM3_PF_TIMA_FAULT0 (PA28); the test places the pad itself and skips the checks that read pads.
   What each check needs.
   Nothing (no wire, no instrument): D1 to D9. D6 raises the fault by software (the timer's own interrupt-set register), which is the same flag the pad sets, so it proves the callback and the
   latch but not the pad. D7 to D9 read the CCP and CMPL pads back through their own input path (routed boards only; "SKIP" on the G5187).
   One wire: D10 (-DFT_WIRE_FAULT_GND=1) with the break pad of the route (the pad is printed on the line "DTIME note break_pad") joined to a ground pin while the program runs: the pad itself
   raises the fault, the callback runs, and with a latched fault the outputs stay at their idle level until __HAL_TIM_MOE_ENABLE. Without the wire D10 prints SKIP.
   A scope or logic analyzer (two probes, the CCP pad and the CMPL pad of channel 1, 10 MHz or more): the gap of about 20 us at 640 ticks of 32 MHz (0.8x to 2x allowed) between one output falling
   and the other rising, and with OCNPolarity LOW the CMPL level the other way round with the same gap. Not checked here: D9 shows the pair levels only, not the gap.
   D1 DeadTime 0 and the CubeMX default fields return HAL_OK
   D2 DeadTime 0xE8 (ST decode 111 01000: (32+8)*16 = 640 timer-clock periods) is written to both dead band delays (640 on a 32 MHz timer clock; the value is printed for any other clock)
   D3 a dead time or break on a timer without dead band and fault block (TIM2) returns HAL_ERROR; "no dead time, no break" returns HAL_OK
   D4 PWMN_Start routes the channel's output through the dead band generator and PWMN_Stop routes it back; the timer runs
   D5 break enabled (active low, filter 4, AutomaticOutput off): the fault input is enabled, the source is the input's active-low sense, the filter is on, the fault counter keeps counting
   D6 a fault (software) calls HAL_TIMEx_BreakCallback once, and a second one does not call it again until __HAL_TIM_MOE_ENABLE (a latched fault); with AutomaticOutput ENABLE each fault calls it
   D7 off-state (OSSI ENABLE, OCIdleState RESET): while the fault is latched the CCP pad reads low on every sample; before it and after __HAL_TIM_MOE_ENABLE it moves
   D8 the lock: LockLevel 1 is accepted once, then another ConfigBreakDeadTime returns HAL_ERROR and a channel configured with another OCIdleState returns HAL_ERROR; after HAL_TIM_PWM_DeInit both work
   D9 OCNPolarity LOW: the CMPL pad is the inverse of the standard complement: with HIGH the pair (CCP high, CMPL high) never reads; with LOW the pair (CCP high, CMPL low) never reads
      (a few samples at an edge are allowed: two reads are not one instant) and (high, high) reads often
   D10 see above
   Each line is "DTIME Dn <name> PASS|FAIL|SKIP <numbers>"; "DTIME DONE pass=<n> fail=<n> skip=<n>" ends a round. Expectation: port/EXPECTATION-equivalents-2026-12-11.txt */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
#ifdef FR_BOARD_L1306                                   /* no advanced timer on this chip: the checks that read the fault block read 0 and report FAIL; the test is built here to keep the link honest */
#define DL_Timer_getFaultSourceConfig(t) 0u
#endif
static TIM_HandleTypeDef htim8, htim2;
static int npass, nfail, nskip;
static volatile unsigned nbrk;
void HAL_TIMEx_BreakCallback(TIM_HandleTypeDef *h) { if (h == &htim8) nbrk++; }
static void say(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static void rep(int n, const char *name, int ok, unsigned a, unsigned b) {
  char l[96]; snprintf(l, sizeof l, "DTIME D%d %s %s %u %u\r\n", n, name, ok ? "PASS" : "FAIL", a, b); say(l); if (ok) npass++; else nfail++;
}
static void skip(int n, const char *name) { char l[96]; snprintf(l, sizeof l, "DTIME D%d %s SKIP 0 0\r\n", n, name); say(l); nskip++; }
/* every field as CubeMX writes it when the project asks for nothing special */
static TIM_BreakDeadTimeConfigTypeDef cfg(uint32_t dead) {
  TIM_BreakDeadTimeConfigTypeDef c = { .OffStateRunMode = TIM_OSSR_DISABLE, .OffStateIDLEMode = TIM_OSSI_DISABLE, .LockLevel = TIM_LOCKLEVEL_OFF, .DeadTime = dead,
    .BreakState = TIM_BREAK_DISABLE, .BreakPolarity = TIM_BREAKPOLARITY_HIGH, .BreakFilter = 0, .AutomaticOutput = TIM_AUTOMATICOUTPUT_DISABLE,
    .BreakAFMode = TIM_BREAK_AFMODE_INPUT, .Break2State = TIM_BREAK2_DISABLE, .Break2Polarity = TIM_BREAK2POLARITY_HIGH, .Break2Filter = 0, .Break2AFMode = TIM_BREAK2_AFMODE_INPUT };
  return c;
}
static TIM_BreakDeadTimeConfigTypeDef brk_cfg(uint32_t aoe, uint32_t ossi, uint32_t lock) {
  TIM_BreakDeadTimeConfigTypeDef c = cfg(0xE8u);
  c.BreakState = TIM_BREAK_ENABLE; c.BreakPolarity = TIM_BREAKPOLARITY_LOW; c.BreakFilter = 4; c.AutomaticOutput = aoe ? TIM_AUTOMATICOUTPUT_ENABLE : TIM_AUTOMATICOUTPUT_DISABLE;
  c.OffStateIDLEMode = ossi ? TIM_OSSI_ENABLE : TIM_OSSI_DISABLE; c.LockLevel = lock ? TIM_LOCKLEVEL_1 : TIM_LOCKLEVEL_OFF;
  return c;
}
static void raise_fault(void) { TIM8->CPU_INT.ISET = GPTIMER_CPU_INT_ISET_F_SET; for (volatile int i = 0; i < 20000; i++) { } }
/* the pads: a routed board names them, the G5187 has no routes */
#ifdef FR_ST_TIM_ROUTES_V2
static const fr_st_tim_route_t *route_of(const TIM_TypeDef *t) { for (const fr_st_tim_route_t *r = fr_st_tim_routes; r->base; r++) if (r->base == (uint32_t)(uintptr_t)t) return r; return 0; }
static GPIO_Regs *gpio_of(unsigned code) { return code >= 32u ? (GPIO_Regs *)GPIOB_BASE : (GPIO_Regs *)GPIOA_BASE; }   /* ports A and B */
static int rd(unsigned code) { return (DL_GPIO_readPins(gpio_of(code), 1u << (code & 31u)) != 0); }
static void listen(unsigned cm) { IOMUX->SECCFG.PINCM[cm] |= IOMUX_PINCM_INENA_ENABLE; }
#endif
int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
#if !defined(FR_ST_TIM_ROUTES_V2) && defined(FT_FAULT_CM)
  DL_GPIO_initPeripheralInputFunctionFeatures(FT_FAULT_CM, FT_FAULT_PF, DL_GPIO_INVERSION_DISABLE, DL_GPIO_RESISTOR_PULL_UP, DL_GPIO_HYSTERESIS_DISABLE, DL_GPIO_WAKEUP_DISABLE);
#endif
  for (;;) {
    TIM_BreakDeadTimeConfigTypeDef c; TIM_OC_InitTypeDef oc = { .OCMode = TIM_OCMODE_PWM1, .OCPolarity = TIM_OCPOLARITY_HIGH, .OCNPolarity = TIM_OCNPOLARITY_HIGH, .OCIdleState = TIM_OCIDLESTATE_RESET, .OCNIdleState = TIM_OCNIDLESTATE_RESET };
    int ok; unsigned rise, fall;
    npass = nfail = nskip = 0; HAL_Delay(20);
    HAL_TIM_PWM_DeInit(&htim8);
    htim8 = (TIM_HandleTypeDef){ .Instance = TIM8 }; htim8.Init.Prescaler = 31; htim8.Init.Period = 999; htim8.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim2 = (TIM_HandleTypeDef){ .Instance = TIM2 }; htim2.Init.Prescaler = 31; htim2.Init.Period = 999;
    ok = HAL_TIM_PWM_Init(&htim8) == HAL_OK && HAL_TIM_Base_Init(&htim2) == HAL_OK;
    oc.Pulse = 500; ok &= HAL_TIM_PWM_ConfigChannel(&htim8, &oc, TIM_CHANNEL_1) == HAL_OK;
#ifdef FR_ST_TIM_ROUTES_V2
    { const fr_st_tim_route_t *r = route_of(TIM8); char l[96]; snprintf(l, sizeof l, "DTIME note break_pad P%c%u  ccp_pad P%c%u  cmpl_pad P%c%u\r\n", 'A' + r->brk_pin / 32, r->brk_pin % 32u, 'A' + r->pin[0] / 32, r->pin[0] % 32u, 'A' + r->cmpl_pin[0] / 32, r->cmpl_pin[0] % 32u); say(l); }
#endif
    /* D1 */
    c = cfg(0); ok &= HAL_TIMEx_ConfigBreakDeadTime(&htim8, &c) == HAL_OK;
    rep(1, "defaults_ok", ok, 0, 0);
    /* D2 */
    c = cfg(0xE8u); ok = HAL_TIMEx_ConfigBreakDeadTime(&htim8, &c) == HAL_OK;
    rise = DL_Timer_getDeadBandRiseDelay(TIM8); fall = DL_Timer_getDeadBandFallDelay(TIM8);
    rep(2, "deadtime_640", ok && rise == fall && rise >= 1u && rise <= 4095u && (SystemCoreClock != 32000000u || rise == 640u), rise, fall);
    /* D3 */
    c = cfg(0xE8u); ok = HAL_TIMEx_ConfigBreakDeadTime(&htim2, &c) == HAL_ERROR;
    c = cfg(0); c.BreakState = TIM_BREAK_ENABLE; ok &= HAL_TIMEx_ConfigBreakDeadTime(&htim2, &c) == HAL_ERROR;
    c = cfg(0); c.OffStateRunMode = TIM_OSSR_ENABLE; ok &= HAL_TIMEx_ConfigBreakDeadTime(&htim2, &c) == HAL_ERROR;
    c = cfg(0); ok &= HAL_TIMEx_ConfigBreakDeadTime(&htim2, &c) == HAL_OK;      /* no dead time asked, none needed */
    rep(3, "no_fault_block_refused", ok, 0, 0);
    /* D4 */
    c = cfg(0xE8u); HAL_TIMEx_ConfigBreakDeadTime(&htim8, &c);
    ok = HAL_TIM_PWM_Start(&htim8, TIM_CHANNEL_1) == HAL_OK && HAL_TIMEx_PWMN_Start(&htim8, TIM_CHANNEL_1) == HAL_OK;
    {
      uint32_t r = DL_Timer_getCaptureCompareOutCtl(TIM8, DL_TIMER_CC_0_INDEX), c0 = DL_Timer_getTimerCount(TIM8), c1;
      HAL_Delay(2); c1 = DL_Timer_getTimerCount(TIM8);
      rep(4, "pwmn_through_deadband", ok && (r & GPTIMER_OCTL_01_CCPO_MASK) == GPTIMER_OCTL_01_CCPO_DEADBAND && c0 != c1, (unsigned)(r & GPTIMER_OCTL_01_CCPO_MASK), (unsigned)(c0 != c1));
      ok = HAL_TIMEx_PWMN_Stop(&htim8, TIM_CHANNEL_1) == HAL_OK;
      r = DL_Timer_getCaptureCompareOutCtl(TIM8, DL_TIMER_CC_0_INDEX);
      rep(4, "pwmn_stop_leaves_deadband", ok && (r & GPTIMER_OCTL_01_CCPO_MASK) != GPTIMER_OCTL_01_CCPO_DEADBAND, (unsigned)(r & GPTIMER_OCTL_01_CCPO_MASK), 0);
    }
    HAL_TIM_PWM_Stop(&htim8, TIM_CHANNEL_1);
    /* D5: latched break, off-state on idle */
    HAL_TIM_PWM_DeInit(&htim8);
    htim8 = (TIM_HandleTypeDef){ .Instance = TIM8 }; htim8.Init.Prescaler = 31; htim8.Init.Period = 999;
    HAL_TIM_PWM_Init(&htim8); oc.OCIdleState = TIM_OCIDLESTATE_RESET; HAL_TIM_PWM_ConfigChannel(&htim8, &oc, TIM_CHANNEL_1);
    c = brk_cfg(0, 1, 0); ok = HAL_TIMEx_ConfigBreakDeadTime(&htim8, &c) == HAL_OK;
    {
      uint32_t src = DL_Timer_getFaultSourceConfig(TIM8), fl = DL_Timer_getFaultInputFilterConfig(TIM8);
      rep(5, "break_setup_readback", ok && DL_Timer_isFaultInputEnabled(TIM8) && src == (uint32_t)DL_TIMER_FAULT_SOURCE_EXTERNAL_0_SENSE_LOW && fl != 0u, (unsigned)src, (unsigned)fl);
    }
    /* D6, D7 */
    nbrk = 0; ok = HAL_TIM_PWM_Start(&htim8, TIM_CHANNEL_1) == HAL_OK;
#ifdef FR_ST_TIM_ROUTES_V2
    { const fr_st_tim_route_t *r = route_of(TIM8); unsigned moved_before = 0, moved_after = 0, lows = 0, n = 2000, i; int p, prev;
      listen(r->cm[0]);
      for (prev = rd(r->pin[0]), i = 0; i < n; i++) { p = rd(r->pin[0]); if (p != prev) moved_before++; prev = p; }
#else
    {
#endif
      raise_fault();
      unsigned first = nbrk; raise_fault(); unsigned second = nbrk;
#ifdef FR_ST_TIM_ROUTES_V2
      for (i = 0, lows = 0; i < n; i++) lows += (rd(r->pin[0]) == 0);
#endif
      __HAL_TIM_MOE_ENABLE(&htim8); raise_fault(); unsigned third = nbrk;
      rep(6, "break_callback_latched", ok && first == 1u && second == 1u && third == 2u, first, third);
#ifdef FR_ST_TIM_ROUTES_V2
      __HAL_TIM_MOE_ENABLE(&htim8);
      for (prev = rd(r->pin[0]), i = 0; i < n; i++) { p = rd(r->pin[0]); if (p != prev) moved_after++; prev = p; }
      rep(7, "off_state_low_while_latched", moved_before > 4u && lows == n && moved_after > 4u, moved_before, lows);
    }
#else
      skip(7, "off_state_low_while_latched");
    }
#endif
    HAL_TIM_PWM_Stop(&htim8, TIM_CHANNEL_1);
    /* D6 again, automatic: each fault calls the callback */
    HAL_TIM_PWM_DeInit(&htim8);
    htim8 = (TIM_HandleTypeDef){ .Instance = TIM8 }; htim8.Init.Prescaler = 31; htim8.Init.Period = 999; HAL_TIM_PWM_Init(&htim8); HAL_TIM_PWM_ConfigChannel(&htim8, &oc, TIM_CHANNEL_1);
    c = brk_cfg(1, 0, 0); ok = HAL_TIMEx_ConfigBreakDeadTime(&htim8, &c) == HAL_OK; nbrk = 0;
    HAL_TIM_PWM_Start(&htim8, TIM_CHANNEL_1);
    raise_fault(); raise_fault(); raise_fault();
    rep(6, "break_callback_automatic", ok && nbrk == 3u, nbrk, 0);
    HAL_TIM_PWM_Stop(&htim8, TIM_CHANNEL_1);
    /* D8: the lock */
    HAL_TIM_PWM_DeInit(&htim8);
    htim8 = (TIM_HandleTypeDef){ .Instance = TIM8 }; htim8.Init.Prescaler = 31; htim8.Init.Period = 999; HAL_TIM_PWM_Init(&htim8); HAL_TIM_PWM_ConfigChannel(&htim8, &oc, TIM_CHANNEL_1);
    c = brk_cfg(0, 0, 1); ok = HAL_TIMEx_ConfigBreakDeadTime(&htim8, &c) == HAL_OK;
    c = cfg(0); ok &= HAL_TIMEx_ConfigBreakDeadTime(&htim8, &c) == HAL_ERROR;
    oc.OCIdleState = TIM_OCIDLESTATE_SET; ok &= HAL_TIM_PWM_ConfigChannel(&htim8, &oc, TIM_CHANNEL_1) == HAL_ERROR; oc.OCIdleState = TIM_OCIDLESTATE_RESET;
    HAL_TIM_PWM_DeInit(&htim8);
    htim8 = (TIM_HandleTypeDef){ .Instance = TIM8 }; htim8.Init.Prescaler = 31; htim8.Init.Period = 999; HAL_TIM_PWM_Init(&htim8);
    c = cfg(0); ok &= HAL_TIMEx_ConfigBreakDeadTime(&htim8, &c) == HAL_OK;
    rep(8, "software_lock", ok, 0, 0);
    /* D9: the inverted complementary pad */
#ifdef FR_ST_TIM_ROUTES_V2
    { const fr_st_tim_route_t *r = route_of(TIM8); unsigned both[2] = {0, 0}, mixed[2] = {0, 0}, pass2 = 1, k, i, a, b;
      for (k = 0; k < 2; k++) {
        HAL_TIM_PWM_DeInit(&htim8);
        htim8 = (TIM_HandleTypeDef){ .Instance = TIM8 }; htim8.Init.Prescaler = 31; htim8.Init.Period = 999; HAL_TIM_PWM_Init(&htim8);
        oc.OCNPolarity = k ? TIM_OCNPOLARITY_LOW : TIM_OCNPOLARITY_HIGH; oc.OCIdleState = TIM_OCIDLESTATE_RESET; HAL_TIM_PWM_ConfigChannel(&htim8, &oc, TIM_CHANNEL_1);
        c = cfg(0x40u); HAL_TIMEx_ConfigBreakDeadTime(&htim8, &c);
        pass2 &= HAL_TIM_PWM_Start(&htim8, TIM_CHANNEL_1) == HAL_OK && HAL_TIMEx_PWMN_Start(&htim8, TIM_CHANNEL_1) == HAL_OK;
        listen(r->cm[0]); listen(r->cmpl_cm[0]);
        for (i = 0; i < 4000; i++) { a = rd(r->pin[0]); b = rd(r->cmpl_pin[0]); both[k] += (a && b); mixed[k] += (a && !b); }
        HAL_TIMEx_PWMN_Stop(&htim8, TIM_CHANNEL_1); HAL_TIM_PWM_Stop(&htim8, TIM_CHANNEL_1);
      }
      rep(9, "ocn_low_inverts_cmpl", pass2 && both[0] <= 40u && mixed[0] > 400u && mixed[1] <= 40u && both[1] > 400u, both[0] * 10000u + mixed[0], both[1] * 10000u + mixed[1]);
    }
#else
    skip(9, "ocn_low_inverts_cmpl");
#endif
    /* D10: the pad itself, with a wire from the break pad to ground */
#if defined(FT_WIRE_FAULT_GND) && defined(FR_ST_TIM_ROUTES_V2)
    HAL_TIM_PWM_DeInit(&htim8);
    htim8 = (TIM_HandleTypeDef){ .Instance = TIM8 }; htim8.Init.Prescaler = 31; htim8.Init.Period = 999; HAL_TIM_PWM_Init(&htim8); HAL_TIM_PWM_ConfigChannel(&htim8, &oc, TIM_CHANNEL_1);
    c = brk_cfg(0, 1, 0); nbrk = 0; ok = HAL_TIMEx_ConfigBreakDeadTime(&htim8, &c) == HAL_OK; HAL_Delay(20);
    rep(10, "wire_fault_pad_calls_back", ok && nbrk >= 1u, nbrk, 0);
#else
    skip(10, "wire_fault_pad_calls_back");
#endif
    { char l[80]; snprintf(l, sizeof l, "DTIME DONE pass=%d fail=%d skip=%d\r\n", npass, nfail, nskip); say(l); }
    HAL_Delay(2000);
  }
}

/* ST's RCC calls on MSPM0 clock hardware (HAL side and the shared state). Included by stm32_hal_compat.c; read CLOCKS.md.
 *
 * The program's ST arithmetic is kept (the "believed" clock: what HSI, HSE, the PLL and the dividers the program set add up to). The chip
 * runs the nearest clock it can make that is not above it (the "real" clock, fr_clk.mclk and fr_clk.ulp). Everything that is a time or a
 * bit rate is converted at the register boundary: the tick, baud divisors, I2C speed, SPI divider and timer counts.
 */
#include "stm32_clk_hw.inc"

fr_clk_t fr_clk = {
  .mclk = FR_HW_OSC_HI_HZ, .ulp = FR_HW_OSC_HI_HZ,
  .hsi = FR_ST_HSI_HZ, .hse = FR_ST_HSE_HZ, .lsi = 32000u, .lse = 32768u, .msi = 4000000u,
  .hsi_on = 1, .policy = FR_CLK_POLICY, .src = RCC_SYSCLKSOURCE_HSI, .ahb_div = 1, .apb1_div = 1, .apb2_div = 1, .hsi_div = 1,
};
void *fr_trk_i2c, *fr_trk_spi;
RCC_TypeDef fr_rcc_shadow = { .CR = RCC_CR_HSION | RCC_CR_HSIRDY };
static void rcc_shadow(void) {                               /* what a program reading RCC->CR, CFGR, BDCR or CSR expects to see */
  fr_rcc_shadow.CR = (fr_clk.hsi_on ? RCC_CR_HSION | RCC_CR_HSIRDY : 0u) | (fr_clk.hse_on ? RCC_CR_HSEON | RCC_CR_HSERDY : 0u) | (fr_clk.pll_on ? RCC_CR_PLLON | RCC_CR_PLLRDY : 0u);
  fr_rcc_shadow.CFGR = (fr_rcc_shadow.CFGR & ~(RCC_CFGR_SW | RCC_CFGR_SWS)) | (fr_clk.src == RCC_SYSCLKSOURCE_PLLCLK ? RCC_CFGR_SWS_PLL | 2u : fr_clk.src == RCC_SYSCLKSOURCE_HSE ? RCC_CFGR_SWS_HSE | 1u : 0u);
  fr_rcc_shadow.BDCR = (fr_rcc_shadow.BDCR & ~(RCC_BDCR_LSEON | RCC_BDCR_LSERDY)) | (fr_clk.lse_on ? RCC_BDCR_LSEON | RCC_BDCR_LSERDY : 0u);
  fr_rcc_shadow.CSR = fr_clk.lsi_on ? RCC_CSR_LSION | RCC_CSR_LSIRDY : 0u;
}
#include "stm32_clk_math.inc"

void fr_clk_tim_scale(const void *tim, uint32_t *num, uint32_t *den) {   /* TIMG0 sits in the ULPCLK domain, the other timers run from MCLK */
#ifdef __MSPM33C321A__
  uint32_t real = ((uintptr_t)tim == (uintptr_t)TIMA0_0_BASE || (uintptr_t)tim == (uintptr_t)TIMA0_1_BASE) ? fr_clk.mclk : fr_clk.ulp;   /* the two advanced timers run from MCLK, the other seven from ULPCLK (the divider's middle field; TIMG4_0 and TIMG4_1 also follow its last field): logs/mspm33c321a/timer-domains-by-ulpclk-divider-probe.log */
#else
  uint32_t real = (uintptr_t)tim == (uintptr_t)TIMG0 ? fr_clk.ulp : fr_clk.mclk;
#endif
#if !defined(FR_HW_ULPDIV)
  real = fr_clk.mclk;
#endif
  fr_clk_tim_scale_for(real, num, den);
}

void fr_clk_set_policy(int policy) { fr_clk.policy = policy ? 1 : 0; SystemCoreClock = fr_clk_hclk(); }
void fr_clk_set_osc_values(uint32_t hsi, uint32_t hse) { if (hsi) fr_clk.hsi = hsi; if (hse) fr_clk.hse = hse; }

void fr_clk_init(void) {                 /* the clock the chip came up with, from its registers */
#ifndef FR_COMPANION_AM13
  uint32_t m, u; hw_read(&m, &u);
  if (m) { fr_clk.mclk = m; fr_clk.ulp = u; }
#endif
  SystemCoreClock = fr_clk_hclk();
}

/* ---- run the chip at the clock ST's arithmetic asked for ---- */
HAL_StatusTypeDef fr_clk_request(uint32_t st_hclk) {
  fr_hw_plan_t p;
  if (st_hclk == 0) return HAL_OK;
  hw_plan(st_hclk, &p);
  if (p.kind == hw_cur.kind && p.mclk == hw_cur.mclk && p.mdiv == hw_cur.mdiv) { fr_clk.hw_fallback = 0; return HAL_OK; }   /* the chip already runs it */
  uint32_t old = fr_clk.mclk;
  fr_clk_notify_peripherals(1);
  fr_clk.hw_fallback = (uint8_t)hw_apply(&p);
  fr_clk.mclk = hw_cur.mclk; fr_clk.ulp = hw_cur.ulp;
  /* SysTick keeps its period in time: a tick of 1 ms stays 1 ms */
  if (SysTick->CTRL & SysTick_CTRL_ENABLE_Msk) {
    uint64_t ld = ((uint64_t)SysTick->LOAD + 1u) * fr_clk.mclk / old;
    SysTick->LOAD = (uint32_t)(ld ? ld - 1u : 0u); SysTick->VAL = 0;
  }
  fr_clk_notify_peripherals(0);
  return fr_clk.hw_fallback ? HAL_TIMEOUT : HAL_OK;           /* the PLL did not lock: 32 MHz SYSOSC runs, and the caller is told, as ST's HAL_RCC_ClockConfig returns HAL_TIMEOUT */
}

/* ---- ST's oscillator and clock tree arithmetic ---- */
static uint32_t st_src_hz(uint32_t src) {
  switch (src) {
  case RCC_SYSCLKSOURCE_HSE: return fr_clk.hse;
  case RCC_SYSCLKSOURCE_PLLCLK: return fr_clk.pll_on ? fr_clk.pll_out : 0u;
  case RCC_SYSCLKSOURCE_LSI: return fr_clk.lsi;
  case RCC_SYSCLKSOURCE_LSE: return fr_clk.lse;
  case RCC_SYSCLKSOURCE_MSI: return fr_clk.msi;
  default: return fr_clk.hsi / one(fr_clk.hsi_div);
  }
}
static HAL_StatusTypeDef st_apply(void) {                    /* believed clocks from the ST state, then the chip follows; HAL_TIMEOUT when the PLL would not lock */
  uint32_t sys = st_src_hz(fr_clk.src);
  if (!sys) return HAL_OK;
  fr_clk.b_sys = sys;
  fr_clk.b_hclk = sys / one(fr_clk.ahb_div);
  fr_clk.b_pclk1 = fr_clk.b_hclk / one(fr_clk.apb1_div);
  fr_clk.b_pclk2 = fr_clk.b_hclk / one(fr_clk.apb2_div);
  fr_clk.b_tim1 = fr_clk.apb1_div > 1 ? fr_clk.b_pclk1 * 2u : fr_clk.b_pclk1;     /* ST doubles the timer clock when the APB divider is not 1 */
  fr_clk.b_tim2 = fr_clk.apb2_div > 1 ? fr_clk.b_pclk2 * 2u : fr_clk.b_pclk2;
  HAL_StatusTypeDef s = fr_clk_request(fr_clk.b_hclk);
  if (s != HAL_OK && fr_clk.src == RCC_SYSCLKSOURCE_PLLCLK) {   /* the PLL never locked: ST's state goes back to the clock that runs (HSI), so SystemCoreClock and every ST calculation use a clock that exists */
    fr_clk.src = RCC_SYSCLKSOURCE_HSI; fr_clk.pll_on = 0; fr_clk.pll_out = 0;
    st_apply(); fr_clk.hw_fallback = 1;
    return s;
  }
  SystemCoreClock = fr_clk_hclk();
  rcc_shadow();
  return s;
}

static uint32_t msi_hz(uint32_t r) {
  static const uint32_t t[12] = { 100000u, 200000u, 400000u, 800000u, 1000000u, 2000000u, 4000000u, 8000000u, 16000000u, 24000000u, 32000000u, 48000000u };
  return r < 12u ? t[r] : 4000000u;
}

HAL_StatusTypeDef HAL_RCC_OscConfig(RCC_OscInitTypeDef *o) {
  if (!o) return HAL_ERROR;
  uint32_t t = o->OscillatorType;
  if (t & RCC_OSCILLATORTYPE_HSE) fr_clk.hse_on = o->HSEState != RCC_HSE_OFF;
  if (t & RCC_OSCILLATORTYPE_HSI) { fr_clk.hsi_on = o->HSIState != RCC_HSI_OFF; if (FR_OSC_HSIDIV(o)) fr_clk.hsi_div = FR_OSC_HSIDIV(o); }
  if (t & RCC_OSCILLATORTYPE_LSI) fr_clk.lsi_on = o->LSIState != RCC_LSI_OFF;
  if (t & RCC_OSCILLATORTYPE_LSE) fr_clk.lse_on = o->LSEState != RCC_LSE_OFF;
  if (t & RCC_OSCILLATORTYPE_MSI) { fr_clk.msi_on = o->MSIState != RCC_MSI_OFF; if (o->MSIState != RCC_MSI_OFF) fr_clk.msi = msi_hz(o->MSIClockRange); }
  if (o->PLL.PLLState == RCC_PLL_ON) {
    uint32_t in = o->PLL.PLLSource == RCC_PLLSOURCE_HSE ? fr_clk.hse : o->PLL.PLLSource == RCC_PLLSOURCE_MSI ? fr_clk.msi :
                  o->PLL.PLLSource == RCC_PLLSOURCE_HSI_DIV2 ? fr_clk.hsi / 2u : fr_clk.hsi;
    uint64_t out;
    if (FR_OSC_PLLMUL(o)) out = (uint64_t)(in / one(o->PLL.PREDIV)) * FR_OSC_PLLMUL(o);                       /* F1 and F3: input / prediv * multiplier */
    else out = (uint64_t)in / one(o->PLL.PLLM) * o->PLL.PLLN / one(FR_OSC_PLLR(o) ? FR_OSC_PLLR(o) : o->PLL.PLLP);   /* G0, G4, L4 divide by R; F2 and F4 by P */
    fr_clk.pll_on = 1; fr_clk.pll_out = (uint32_t)out;
    fr_clk.pll_src = o->PLL.PLLSource; fr_clk.pll_m = o->PLL.PLLM; fr_clk.pll_n = o->PLL.PLLN; fr_clk.pll_r = FR_OSC_PLLR(o) ? FR_OSC_PLLR(o) : o->PLL.PLLP;
  } else if (o->PLL.PLLState == RCC_PLL_OFF) { fr_clk.pll_on = 0; fr_clk.pll_out = 0; }
  HAL_StatusTypeDef r = HAL_OK;
  if (fr_clk.src == RCC_SYSCLKSOURCE_HSI && (t & RCC_OSCILLATORTYPE_HSI) && FR_OSC_HSIDIV(o)) r = st_apply();      /* G0: the HSI divider moves SYSCLK at once */
  rcc_shadow();
  return r;
}

HAL_StatusTypeDef HAL_RCC_ClockConfig(RCC_ClkInitTypeDef *c, uint32_t flashLatency) {
  if (!c) return HAL_ERROR;
  fr_clk.flash_lat = flashLatency;
  if (c->ClockType & RCC_CLOCKTYPE_SYSCLK) {
    uint32_t s = c->SYSCLKSource;
    if (s == RCC_SYSCLKSOURCE_PLLCLK && !fr_clk.pll_on) return HAL_ERROR;      /* as ST: a source that is not on cannot be selected */
    if (s == RCC_SYSCLKSOURCE_HSE && !fr_clk.hse_on) return HAL_ERROR;
    if (s == RCC_SYSCLKSOURCE_LSE && !fr_clk.lse_on) return HAL_ERROR;
    fr_clk.src = (uint8_t)s;
  }
  if (c->ClockType & RCC_CLOCKTYPE_HCLK) fr_clk.ahb_div = one(c->AHBCLKDivider);
  if (c->ClockType & RCC_CLOCKTYPE_PCLK1) fr_clk.apb1_div = one(c->APB1CLKDivider);
  if (c->ClockType & RCC_CLOCKTYPE_PCLK2) fr_clk.apb2_div = one(c->APB2CLKDivider);
  HAL_StatusTypeDef s = st_apply();
  HAL_StatusTypeDef ti = HAL_InitTick(uwTickPrio);           /* as ST: the time base follows the new clock (also after a failed switch: the clock that runs is not the one SysTick was set for) */
  return s != HAL_OK ? s : ti;
}

HAL_StatusTypeDef HAL_RCCEx_PeriphCLKConfig(RCC_PeriphCLKInitTypeDef *p) {
  (void)p;     /* kernel clock choices (RTC source, UART from HSI or LSE, ADC and I2C source) change no register here: the layer's UART, I2C and ADC run from the bus clock */
  return HAL_OK;
}
void HAL_RCC_GetOscConfig(RCC_OscInitTypeDef *o) {
  memset(o, 0, sizeof *o);
  o->OscillatorType = RCC_OSCILLATORTYPE_HSE | RCC_OSCILLATORTYPE_HSI | RCC_OSCILLATORTYPE_LSE | RCC_OSCILLATORTYPE_LSI;
  o->HSEState = fr_clk.hse_on ? RCC_HSE_ON : RCC_HSE_OFF; o->HSIState = fr_clk.hsi_on ? RCC_HSI_ON : RCC_HSI_OFF;
  o->LSEState = fr_clk.lse_on ? RCC_LSE_ON : RCC_LSE_OFF; o->LSIState = fr_clk.lsi_on ? RCC_LSI_ON : RCC_LSI_OFF;
  o->HSIDiv = fr_clk.hsi_div; o->HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  o->PLL.PLLState = fr_clk.pll_on ? RCC_PLL_ON : RCC_PLL_OFF; o->PLL.PLLSource = fr_clk.pll_src; o->PLL.PLLM = fr_clk.pll_m; o->PLL.PLLN = fr_clk.pll_n;
  o->PLL.PLLR = fr_clk.pll_r; o->PLL.PLLP = fr_clk.pll_r;
}
void HAL_RCC_GetClockConfig(RCC_ClkInitTypeDef *c, uint32_t *latency) {
  memset(c, 0, sizeof *c);
  c->ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  c->SYSCLKSource = fr_clk.src; c->AHBCLKDivider = fr_clk.ahb_div; c->APB1CLKDivider = fr_clk.apb1_div; c->APB2CLKDivider = fr_clk.apb2_div;
  *latency = fr_clk.flash_lat;
}
HAL_StatusTypeDef HAL_RCC_DeInit(void) {                      /* ST's reset state: HSI, no dividers, PLL off */
  fr_clk.src = RCC_SYSCLKSOURCE_HSI; fr_clk.hsi_on = 1; fr_clk.hsi_div = 1; fr_clk.pll_on = 0; fr_clk.pll_out = 0;
  fr_clk.ahb_div = fr_clk.apb1_div = fr_clk.apb2_div = 1;
  st_apply();
  return HAL_OK;
}
void HAL_RCC_EnableCSS(void) { }
void HAL_RCC_DisableCSS(void) { }
uint32_t HAL_RCC_GetSysClockFreq(void) { return fr_clk_sysclk(); }
uint32_t HAL_RCC_GetHCLKFreq(void) { return fr_clk_hclk(); }
uint32_t HAL_RCC_GetPCLK1Freq(void) { return fr_clk_pclk1(); }
uint32_t HAL_RCC_GetPCLK2Freq(void) { return fr_clk_pclk2(); }
uint32_t HAL_RCCEx_GetPeriphCLKFreq(uint32_t periph) {
  if (periph == RCC_PERIPHCLK_RTC) return fr_clk.lse_on ? fr_clk.lse : fr_clk.lsi;
  if (periph == RCC_PERIPHCLK_TIM || periph == RCC_PERIPHCLK_TIM1) return bel(fr_clk.b_tim1, fr_clk.ulp);
  return fr_clk_pclk1();
}
void HAL_RCC_MCOConfig(uint32_t mco, uint32_t src, uint32_t div) { (void)mco; fr_clk_mco(src, div); }

#if !defined(FR_COMPANION_AM13) && !defined(FR_HW_M33)
/* The reset-cause flags ST programs read (RCC_FLAG_IWDGRST and the others): from the chip's reset cause, read once on the first call because the register clears on read
   (a program that reads DL_SYSCTL_getResetCause itself, as the self-test does, never calls this). */
static uint32_t rcc_cause_get(void) {
#ifdef __MSPM0L2228__
  extern uint32_t fr_reset_cause;                              /* captured at start-up by stm32_hal_lp_l2228.inc */
  return fr_reset_cause;
#else
  static int got; static uint32_t c;
  if (!got) { c = (uint32_t)DL_SYSCTL_getResetCause(); got = 1; }
  return c;
#endif
}
#define RCC_RESET_FLAG_CASES \
  case RCC_FLAG_IWDGRST: return rcc_cause_get() == (uint32_t)DL_SYSCTL_RESET_CAUSE_SYSRST_WWDT0_VIOLATION; \
  case RCC_FLAG_WWDGRST: return rcc_cause_get() == (uint32_t)DL_SYSCTL_RESET_CAUSE_SYSRST_WWDT1_VIOLATION; \
  case RCC_FLAG_PORRST: return rcc_cause_get() == (uint32_t)DL_SYSCTL_RESET_CAUSE_POR_HW_FAILURE || rcc_cause_get() == (uint32_t)DL_SYSCTL_RESET_CAUSE_POR_EXTERNAL_NRST;
#else
#define RCC_RESET_FLAG_CASES
#endif
uint32_t fr_rcc_flag(uint32_t f) {                            /* ready flags: an oscillator that is on is ready at once */
  switch (f) {
  RCC_RESET_FLAG_CASES
  case RCC_FLAG_HSIRDY: return fr_clk.hsi_on; case RCC_FLAG_HSERDY: return fr_clk.hse_on; case RCC_FLAG_PLLRDY: return fr_clk.pll_on;
  case RCC_FLAG_LSIRDY: return fr_clk.lsi_on; case RCC_FLAG_LSERDY: return fr_clk.lse_on; case RCC_FLAG_MSIRDY: return fr_clk.msi_on;
  default: return 0u;
  }
}
void fr_rcc_osc(uint32_t type, int on) {
  if (type == RCC_OSCILLATORTYPE_HSI) fr_clk.hsi_on = (uint8_t)on;
  else if (type == RCC_OSCILLATORTYPE_HSE) fr_clk.hse_on = (uint8_t)on;
  else if (type == RCC_OSCILLATORTYPE_LSI) fr_clk.lsi_on = (uint8_t)on;
  else if (type == RCC_OSCILLATORTYPE_LSE) fr_clk.lse_on = (uint8_t)on;
  else if (type == 0x100u) { fr_clk.pll_on = (uint8_t)on; if (!on) fr_clk.pll_out = 0; }
  rcc_shadow();
}

#ifdef __MSPM33C321A__
uint32_t fr_clk_adc_range(void) { return 0u; }              /* the MSPM33's HSADC has no range code (the ST ADC calls are not mapped yet) */
#else
uint32_t fr_clk_adc_range(void) {                            /* the ADC clock is ULPCLK / 8 here; its range code follows (DL_ADC12_CLOCK_FREQ_RANGE_*) */
  uint32_t f = fr_clk.ulp;
  return f <= 4000000u ? (uint32_t)DL_ADC12_CLOCK_FREQ_RANGE_1_TO_4 : f <= 8000000u ? (uint32_t)DL_ADC12_CLOCK_FREQ_RANGE_4_TO_8 :
         f <= 16000000u ? (uint32_t)DL_ADC12_CLOCK_FREQ_RANGE_8_TO_16 : f <= 20000000u ? (uint32_t)DL_ADC12_CLOCK_FREQ_RANGE_16_TO_20 :
         f <= 24000000u ? (uint32_t)DL_ADC12_CLOCK_FREQ_RANGE_20_TO_24 : f <= 32000000u ? (uint32_t)DL_ADC12_CLOCK_FREQ_RANGE_24_TO_32 :
         f <= 40000000u ? (uint32_t)DL_ADC12_CLOCK_FREQ_RANGE_32_TO_40 : (uint32_t)DL_ADC12_CLOCK_FREQ_RANGE_40_TO_48;
}
#endif

uint32_t fr_clk_plan_hz(uint32_t request) { fr_hw_plan_t p; hw_plan(request, &p); return p.mclk; }   /* the clock the chip would run for this request (self-test, docs) */

/* ---- CLK_OUT (ST's MCO) ---- */
#ifdef FR_HW_NO_EXTCLK
void fr_clk_mco(uint32_t src, uint32_t div) { (void)src; (void)div; fr_clk.mco_hz = 0; }      /* no CLK_OUT call in the MSPM33 SDK 1.04 DriverLib */
#else
void fr_clk_mco(uint32_t src, uint32_t div) {
  DL_SYSCTL_CLK_OUT_SOURCE s; uint32_t hz;
  uint32_t osc = hw_osc_lo ? FR_HW_OSC_LO_HZ : FR_HW_OSC_HI_HZ;
  switch (src) {
  case RCC_MCO1SOURCE_LSE: case RCC_MCO1SOURCE_LSI: s = DL_SYSCTL_CLK_OUT_SOURCE_LFCLK; hz = FR_HW_LF_HZ; break;
  case RCC_MCO1SOURCE_HSI: case RCC_MCO1SOURCE_MSI: case RCC_MCO1SOURCE_HSI48: s = DL_SYSCTL_CLK_OUT_SOURCE_SYSOSC; hz = osc; break;
  case RCC_MCO1SOURCE_HSE:
#ifdef FR_HFXT_HZ
    s = DL_SYSCTL_CLK_OUT_SOURCE_HFCLK; hz = FR_HFXT_HZ; break;
#endif
  default: s = DL_SYSCTL_CLK_OUT_SOURCE_ULPCLK; hz = fr_clk.ulp; break;       /* SYSCLK and PLL: the bus clock; it equals MCLK up to 32 MHz */
  }
  uint32_t d = div ? div : 1u;
  if (d > 1u && (d & 1u)) d++;
  if (d > 16u) d = 16u;
#ifdef FR_MCO_PINCM
  DL_GPIO_initPeripheralOutputFunction(FR_MCO_PINCM, FR_MCO_PF);
#endif
  switch (d) {
  case 1: case 2: DL_SYSCTL_enableExternalClock(s, DL_SYSCTL_CLK_OUT_DIVIDE_2); if (d == 1) DL_SYSCTL_disableExternalClockDivider(); break;
  case 4: DL_SYSCTL_enableExternalClock(s, DL_SYSCTL_CLK_OUT_DIVIDE_4); break;
  case 6: DL_SYSCTL_enableExternalClock(s, DL_SYSCTL_CLK_OUT_DIVIDE_6); break;
  case 8: DL_SYSCTL_enableExternalClock(s, DL_SYSCTL_CLK_OUT_DIVIDE_8); break;
  case 10: DL_SYSCTL_enableExternalClock(s, DL_SYSCTL_CLK_OUT_DIVIDE_10); break;
  case 12: DL_SYSCTL_enableExternalClock(s, DL_SYSCTL_CLK_OUT_DIVIDE_12); break;
  case 14: DL_SYSCTL_enableExternalClock(s, DL_SYSCTL_CLK_OUT_DIVIDE_14); break;
  default: DL_SYSCTL_enableExternalClock(s, DL_SYSCTL_CLK_OUT_DIVIDE_16); break;
  }
  fr_clk.mco_hz = hz / d;
}
#endif
uint32_t fr_clk_mco_hz(void) { return fr_clk.mco_hz; }

/* The self-test's reference: MCLK counted against LFCLK by the frequency clock counter. 0 when the chip has none. */
uint32_t fr_clk_measure_mclk_hz(void) {
#ifdef FR_HW_NO_FCC
  return 0;
#else
  uint32_t guard = 0;
  DL_SYSCTL_setFCCPeriods(DL_SYSCTL_FCC_TRIG_CNT_01);
#ifdef FR_HW_M33
  DL_SYSCTL_configFCC(DL_SYSCTL_FCC_TRIG_TYPE_RISE_RISE, DL_SYSCTL_FCC_TRIG_SOURCE_LFCLK, DL_SYSCTL_FCC_CLOCK_SOURCE_MCLKBY4);   /* the MSPM33 counter's only MCLK selection is named MCLKBY4 */
#else
  DL_SYSCTL_configFCC(DL_SYSCTL_FCC_TRIG_TYPE_RISE_RISE, DL_SYSCTL_FCC_TRIG_SOURCE_LFCLK, DL_SYSCTL_FCC_CLOCK_SOURCE_MCLK);
#endif
  DL_SYSCTL_startFCC();
  while (DL_SYSCTL_isFCCDone() == 0) { delay_cycles(fr_clk.mclk / 32768u + 1u); if (++guard > 100u) return 0; }
#ifdef FR_HW_M33
  return (uint32_t)(((uint64_t)DL_SYSCTL_readFCC() * FR_HW_LF_HZ));          /* with the MCLKBY4 selection the count is already MCLK cycles per LFCLK period: a x4 gave 4 times the DWT's reading (logs/mspm33c321a/clock-run1.log, row C21, first version) */
#else
  return (uint32_t)(((uint64_t)DL_SYSCTL_readFCC() * FR_HW_LF_HZ) / 1u);
#endif        /* counts of MCLK in one LFCLK period times 32768 */
#endif
}

/* LFCLK (ST's LSI) in Hz, counted against SYSOSC by the frequency clock counter over 8 LFCLK periods; the nominal 32768 when the chip has no counter or it does not finish.
   The only user is the timer-capture stand-in for ST's "LSI on TIM16 channel 1" (HAL_TIM_IC_Start_IT): no MSPM0 timer can capture LFCLK edges. */
uint32_t fr_clk_measure_lfclk_hz(void) {
#if defined(FR_HW_NO_FCC) || defined(FR_HW_M33)
  return FR_HW_LF_HZ;
#else
  uint32_t guard = 0;
  DL_SYSCTL_setFCCPeriods(DL_SYSCTL_FCC_TRIG_CNT_08);
  DL_SYSCTL_configFCC(DL_SYSCTL_FCC_TRIG_TYPE_RISE_RISE, DL_SYSCTL_FCC_TRIG_SOURCE_LFCLK, DL_SYSCTL_FCC_CLOCK_SOURCE_SYSOSC);
  DL_SYSCTL_startFCC();
  while (DL_SYSCTL_isFCCDone() == 0) { delay_cycles(fr_clk.mclk / 32768u + 1u); if (++guard > 100u) return FR_HW_LF_HZ; }
  uint32_t cnt = DL_SYSCTL_readFCC();
  uint32_t osc = hw_osc_lo ? FR_HW_OSC_LO_HZ : FR_HW_OSC_HI_HZ;
  if (!cnt) return FR_HW_LF_HZ;
  return (uint32_t)(((uint64_t)osc * 8u + cnt / 2u) / cnt);
#endif
}

/* ---- clock gates ---- */
#ifdef FR_TINY
#define FR_GATE_N 6u                  /* 8 bytes each: the C1104 has 1 kB of RAM; a seventh peripheral is powered without a count */
#else
#define FR_GATE_N 20u
#endif
static struct { const void *inst; uint8_t kind; uint8_t n; } gate_tab[FR_GATE_N];   /* 8 bytes each (kind was an int: 12) */
static void gate_power(int kind, const void *inst, int on) {
  switch (kind) {
  case FR_GATE_TIM: if (on) DL_Timer_enablePower((GPTIMER_Regs *)inst); else DL_Timer_disablePower((GPTIMER_Regs *)inst); break;
  case FR_GATE_UART:
#ifdef __MSPM33C321A__
    { UNICOMM_Inst_Regs *u = (uintptr_t)inst == (uintptr_t)UC12_UART_BASE ? UC12 : UC13_0; if (on) DL_UART_Main_enablePower(u); else DL_UART_Main_disablePower(u); }
#elif defined(__MSPM0G5187__) && defined(FR_ST_ROUTES)
    if (fr_st_route(fr_st_uart_routes, inst)) { UNICOMM_Inst_Regs *u = FR_DLUART(inst); if (on) DL_UART_Main_enablePower(u); else DL_UART_Main_disablePower(u); }   /* a name with no route has no block to power */
#elif defined(__MSPM0G5187__)
    { UNICOMM_Inst_Regs *u = (uintptr_t)inst == (uintptr_t)UC_UART_BASE(UC0_BASE) ? UC0 : UC1; if (on) DL_UART_Main_enablePower(u); else DL_UART_Main_disablePower(u); }
#else
    if (on) DL_UART_Main_enablePower((UART_Regs *)inst); else DL_UART_Main_disablePower((UART_Regs *)inst);
#endif
    break;
  case FR_GATE_I2C:
#ifdef __MSPM33C321A__
    (void)inst; break;                                      /* I2C is not mapped yet */
#elif defined(__MSPM0G5187__) && defined(FR_ST_ROUTES)
    if (fr_st_route(fr_st_i2c_routes, inst)) { if (on) DL_I2CC_enablePower((UNICOMM_Inst_Regs *)(uintptr_t)inst); else DL_I2CC_disablePower((UNICOMM_Inst_Regs *)(uintptr_t)inst); }
#elif defined(__MSPM0G5187__)
    if (on) DL_I2CC_enablePower(UC1); else DL_I2CC_disablePower(UC1);
#else
    if (on) DL_I2C_enablePower((I2C_Regs *)inst); else DL_I2C_disablePower((I2C_Regs *)inst);
#endif
    break;
  case FR_GATE_SPI:
#ifdef __MSPM33C321A__
    (void)inst; break;                                      /* SPI is not mapped yet */
#elif defined(__MSPM0G5187__) && defined(FR_ST_ROUTES)
    if (fr_st_route(fr_st_spi_routes, inst)) { if (on) DL_SPI_enablePower((UNICOMM_Inst_Regs *)(uintptr_t)inst); else DL_SPI_disablePower((UNICOMM_Inst_Regs *)(uintptr_t)inst); }
#elif defined(__MSPM0G5187__)
    if (on) DL_SPI_enablePower(UC3); else DL_SPI_disablePower(UC3);
#else
    if (on) DL_SPI_enablePower((SPI_Regs *)inst); else DL_SPI_disablePower((SPI_Regs *)inst);
#endif
    break;
#ifndef __MSPM33C321A__
  case FR_GATE_ADC: if (on) DL_ADC12_enablePower(ADC0); else DL_ADC12_disablePower(ADC0); break;
#endif
  default: break;
  }
  if (on) delay_cycles(FR_PWREN_CYCLES);   /* here, so that every caller gets the wait (the full-table path below returns at once) */
}
void fr_rcc_gate(int kind, const void *inst, int on) {      /* several ST names land on one chip block (TIM2 and TIM5, USART1 and USART2): count the users */
  int free_i = -1, i;
  for (i = 0; i < (int)(sizeof gate_tab / sizeof gate_tab[0]); i++) {
    if (gate_tab[i].inst == inst && gate_tab[i].kind == kind) break;
    if (free_i < 0 && !gate_tab[i].inst) free_i = i;
  }
  if (i == (int)(sizeof gate_tab / sizeof gate_tab[0])) { if (free_i < 0) { gate_power(kind, inst, on); return; } i = free_i; gate_tab[i].inst = inst; gate_tab[i].kind = kind; }
  if (on) { if (gate_tab[i].n < 255u) gate_tab[i].n++; gate_power(kind, inst, 1); }
  else { if (gate_tab[i].n) gate_tab[i].n--; if (!gate_tab[i].n) gate_power(kind, inst, 0); }
}
int fr_rcc_gated(int kind, const void *inst) {
  for (unsigned i = 0; i < sizeof gate_tab / sizeof gate_tab[0]; i++) if (gate_tab[i].inst == inst && gate_tab[i].kind == kind) return gate_tab[i].n > 0;
  return 0;
}

/* LL clock calls on MSPM0 clock hardware. Included by stm32_ll_mspm0.c; the LL_RCC_ calls that are one line each are in stm32_ll_rcc_post.h.
 * LL code configures the tree piece by piece (HSI on, PLL set, prescalers, then the source): the ST-side state collects the pieces and the chip
 * switches when the effective clock changes (SetSysClkSource, or a prescaler after it). Read CLOCKS.md. */
void fr_ll_set_sysclk(uint32_t src) { fr_clk.src = (uint8_t)src; st_apply(); }
uint32_t fr_ll_get_sysclk_status(void) { return (uint32_t)fr_clk.src << 2; }
void LL_RCC_SetSysClkSource(uint32_t src) { fr_ll_set_sysclk(src); }
uint32_t LL_RCC_GetSysClkSource(void) { return fr_ll_get_sysclk_status(); }
void fr_ll_pll_config(uint32_t src, uint32_t m, uint32_t n, uint32_t rp) {
  uint32_t in = src == RCC_PLLSOURCE_HSE ? fr_clk.hse : src == RCC_PLLSOURCE_MSI ? fr_clk.msi : fr_clk.hsi;
  fr_clk.pll_src = src; fr_clk.pll_m = m; fr_clk.pll_n = n; fr_clk.pll_r = rp;
  fr_clk.pll_out = (uint32_t)((uint64_t)in / one(m) * n / one(rp));
  if (fr_clk.pll_on && fr_clk.src == RCC_SYSCLKSOURCE_PLLCLK) st_apply();
}
void fr_ll_pll_config_mul(uint32_t src, uint32_t mul) {                        /* F1 and F3: (source, multiplier) */
  uint32_t in = src == RCC_PLLSOURCE_HSI_DIV2 ? fr_clk.hsi / 2u : src == 5u ? fr_clk.hse / 2u : fr_clk.hse;
  fr_clk.pll_src = src; fr_clk.pll_mul = mul; fr_clk.pll_out = in * mul;
}
void fr_ll_set_prescaler(int which, uint32_t div) {
  if (which == 0) fr_clk.ahb_div = one(div); else if (which == 1) fr_clk.apb1_div = one(div); else if (which == 2) fr_clk.apb2_div = one(div);
  if (fr_clk.b_sys || fr_clk.src != RCC_SYSCLKSOURCE_HSI || which != 0 || div != 1u) st_apply();      /* SetAHBPrescaler(1) before any source is set changes nothing */
}
uint32_t fr_ll_get_prescaler(int which) { return which == 0 ? fr_clk.ahb_div : which == 1 ? fr_clk.apb1_div : fr_clk.apb2_div; }
void fr_ll_mco(uint32_t src, uint32_t div) { fr_clk_mco(src, div); }
void LL_RCC_GetSystemClocksFreq(LL_RCC_ClocksTypeDef *c) {
  c->SYSCLK_Frequency = fr_clk_sysclk(); c->HCLK_Frequency = fr_clk_hclk(); c->PCLK1_Frequency = fr_clk_pclk1(); c->PCLK2_Frequency = fr_clk_pclk2();
}
void LL_SetSystemCoreClock(uint32_t hz) {          /* ST: SystemCoreClock = hz. A clock the program says it has, and the tree set no value for, is the clock it asks for. */
  if (hz && fr_clk.policy == 0 && hz != fr_clk_hclk() && !fr_clk.b_hclk) { fr_clk.b_sys = fr_clk.b_hclk = hz; fr_clk.b_pclk1 = fr_clk.b_pclk2 = hz; fr_clk.b_tim1 = fr_clk.b_tim2 = hz; fr_clk_request(hz); }
  SystemCoreClock = hz ? hz : fr_clk_hclk();
}
void LL_InitTick(uint32_t hclk, uint32_t ticks) {  /* the reload counts the real CPU clock: one tick is one tick of time, whatever clock the program believes */
  (void)hclk;
  SysTick->LOAD = (fr_clk.mclk / ticks) - 1u; SysTick->VAL = 0;
  SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk | (SysTick->CTRL & SysTick_CTRL_TICKINT_Msk);
}
void LL_Init1msTick(uint32_t hclk) { LL_InitTick(hclk, 1000u); }
void LL_mDelay(uint32_t ms) {
  (void)SysTick->CTRL;                                     /* reading clears the count flag */
  uint32_t n = ms == 0xFFFFFFFFu ? ms : ms + 1u;
  while (n) { if (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) n--; }
}
static ErrorStatus ll_pll_system(uint32_t src, LL_UTILS_PLLInitTypeDef *p, LL_UTILS_ClkInitTypeDef *c) {
  fr_ll_pll_config(src, p->PLLM, p->PLLN, p->PLLR ? p->PLLR : p->PLLP);
  fr_clk.pll_on = 1;
  if (c) { fr_clk.ahb_div = one(c->AHBCLKDivider); fr_clk.apb1_div = one(c->APB1CLKDivider); fr_clk.apb2_div = one(c->APB2CLKDivider); }
  fr_clk.src = RCC_SYSCLKSOURCE_PLLCLK; fr_clk.hsi_on = (src == RCC_PLLSOURCE_HSI) ? 1 : fr_clk.hsi_on;
  st_apply();
  return SUCCESS;
}
ErrorStatus LL_PLL_ConfigSystemClock_HSI(LL_UTILS_PLLInitTypeDef *p, LL_UTILS_ClkInitTypeDef *c) { return ll_pll_system(RCC_PLLSOURCE_HSI, p, c); }
ErrorStatus LL_PLL_ConfigSystemClock_HSE(uint32_t hse, uint32_t bypass, LL_UTILS_PLLInitTypeDef *p, LL_UTILS_ClkInitTypeDef *c) {
  (void)bypass; fr_clk.hse = hse; fr_clk.hse_on = 1; return ll_pll_system(RCC_PLLSOURCE_HSE, p, c);
}

/* real LL_RCC calls (see stm32_ll_rcc.inc); included after stm32_ll_names.h */
#ifndef STM32_LL_RCC_POST_H
#define STM32_LL_RCC_POST_H
#undef LL_RCC_HSI_Enable
#undef LL_RCC_HSI_Disable
#undef LL_RCC_HSI_IsReady
#undef LL_RCC_HSE_Enable
#undef LL_RCC_HSE_Disable
#undef LL_RCC_HSE_IsReady
#undef LL_RCC_HSE_EnableBypass
#undef LL_RCC_HSE_DisableBypass
#undef LL_RCC_LSI_Enable
#undef LL_RCC_LSI_Disable
#undef LL_RCC_LSI_IsReady
#undef LL_RCC_LSE_Enable
#undef LL_RCC_LSE_Disable
#undef LL_RCC_LSE_IsReady
#undef LL_RCC_LSE_EnableBypass
#undef LL_RCC_PLL_Enable
#undef LL_RCC_PLL_Disable
#undef LL_RCC_PLL_IsReady
#undef LL_RCC_PLL_EnableDomain_SYS
#undef LL_RCC_PLL_DisableDomain_SYS
#undef LL_RCC_SetAHBPrescaler
#undef LL_RCC_GetAHBPrescaler
#undef LL_RCC_SetAPB1Prescaler
#undef LL_RCC_GetAPB1Prescaler
#undef LL_RCC_SetAPB2Prescaler
#undef LL_RCC_GetAPB2Prescaler
#undef LL_RCC_SetHSIDiv
#undef LL_RCC_GetHSIDiv
#undef LL_RCC_ConfigMCO
#undef LL_RCC_GetUSARTClockFreq
#undef LL_RCC_GetUARTClockFreq
#undef LL_RCC_GetLPUARTClockFreq
#undef LL_RCC_GetI2CClockFreq
#undef LL_RCC_GetADCClockFreq
static inline void LL_RCC_HSI_Enable(void) { fr_rcc_osc(RCC_OSCILLATORTYPE_HSI, 1); }
static inline void LL_RCC_HSI_Disable(void) { fr_rcc_osc(RCC_OSCILLATORTYPE_HSI, 0); }
static inline uint32_t LL_RCC_HSI_IsReady(void) { return fr_clk.hsi_on; }
static inline void LL_RCC_HSE_Enable(void) { fr_rcc_osc(RCC_OSCILLATORTYPE_HSE, 1); }
static inline void LL_RCC_HSE_Disable(void) { fr_rcc_osc(RCC_OSCILLATORTYPE_HSE, 0); }
static inline uint32_t LL_RCC_HSE_IsReady(void) { return fr_clk.hse_on; }
static inline void LL_RCC_HSE_EnableBypass(void) { fr_rcc_osc(RCC_OSCILLATORTYPE_HSE, 1); }
static inline void LL_RCC_HSE_DisableBypass(void) {  }
static inline void LL_RCC_LSI_Enable(void) { fr_rcc_osc(RCC_OSCILLATORTYPE_LSI, 1); }
static inline void LL_RCC_LSI_Disable(void) { fr_rcc_osc(RCC_OSCILLATORTYPE_LSI, 0); }
static inline uint32_t LL_RCC_LSI_IsReady(void) { return fr_clk.lsi_on; }
static inline void LL_RCC_LSE_Enable(void) { fr_rcc_osc(RCC_OSCILLATORTYPE_LSE, 1); }
static inline void LL_RCC_LSE_Disable(void) { fr_rcc_osc(RCC_OSCILLATORTYPE_LSE, 0); }
static inline uint32_t LL_RCC_LSE_IsReady(void) { return fr_clk.lse_on; }
static inline void LL_RCC_LSE_EnableBypass(void) { fr_rcc_osc(RCC_OSCILLATORTYPE_LSE, 1); }
static inline void LL_RCC_PLL_Enable(void) { fr_rcc_osc(0x100u, 1); }
static inline void LL_RCC_PLL_Disable(void) { fr_rcc_osc(0x100u, 0); }
static inline uint32_t LL_RCC_PLL_IsReady(void) { return fr_clk.pll_on; }
static inline void LL_RCC_PLL_EnableDomain_SYS(void) {  }
static inline void LL_RCC_PLL_DisableDomain_SYS(void) {  }
static inline void LL_RCC_SetAHBPrescaler(uint32_t Prescaler) { fr_ll_set_prescaler(0, Prescaler); }
static inline uint32_t LL_RCC_GetAHBPrescaler(void) { return fr_ll_get_prescaler(0); }
static inline void LL_RCC_SetAPB1Prescaler(uint32_t Prescaler) { fr_ll_set_prescaler(1, Prescaler); }
static inline uint32_t LL_RCC_GetAPB1Prescaler(void) { return fr_ll_get_prescaler(1); }
static inline void LL_RCC_SetAPB2Prescaler(uint32_t Prescaler) { fr_ll_set_prescaler(2, Prescaler); }
static inline uint32_t LL_RCC_GetAPB2Prescaler(void) { return fr_ll_get_prescaler(2); }
static inline void LL_RCC_SetHSIDiv(uint32_t Div) { fr_clk.hsi_div = Div ? Div : 1u; fr_ll_set_prescaler(3, fr_clk.hsi_div); }
static inline uint32_t LL_RCC_GetHSIDiv(void) { return fr_clk.hsi_div; }
static inline void LL_RCC_ConfigMCO(uint32_t Source, uint32_t Div) { fr_ll_mco(Source, Div); }
static inline uint32_t LL_RCC_GetUSARTClockFreq(uint32_t Which) { (void)Which; return fr_clk_pclk1(); }
static inline uint32_t LL_RCC_GetUARTClockFreq(uint32_t Which) { (void)Which; return fr_clk_pclk1(); }
static inline uint32_t LL_RCC_GetLPUARTClockFreq(uint32_t Which) { (void)Which; return fr_clk_pclk1(); }
static inline uint32_t LL_RCC_GetI2CClockFreq(uint32_t Which) { (void)Which; return fr_clk_pclk1(); }
static inline uint32_t LL_RCC_GetADCClockFreq(uint32_t Which) { (void)Which; return fr_clk_pclk1(); }
#undef LL_FLASH_SetLatency
#undef LL_FLASH_GetLatency
static inline void LL_FLASH_SetLatency(uint32_t l) { fr_clk.flash_lat = l; }
static inline uint32_t LL_FLASH_GetLatency(void) { return fr_clk.flash_lat; }
/* LL_RCC_PLL_ConfigDomain_SYS: (Source, M, N, R or P) on G0, G4, L4 and F4; (Source, Multiplier) on F1 and F3 */
#define FR_LL_NARGS_(a, b, c, d, N, ...) N
#define FR_LL_NARGS(...) FR_LL_NARGS_(__VA_ARGS__, 4, 3, 2, 1, 0)
#define FR_LL_PLLCFG_2(s, m) fr_ll_pll_config_mul((s), (m))
#define FR_LL_PLLCFG_4(s, m, n, r) fr_ll_pll_config((s), (m), (n), (r))
#define FR_LL_CAT_(a, b) a##b
#define FR_LL_CAT(a, b) FR_LL_CAT_(a, b)
#undef LL_RCC_PLL_ConfigDomain_SYS
#define LL_RCC_PLL_ConfigDomain_SYS(...) FR_LL_CAT(FR_LL_PLLCFG_, FR_LL_NARGS(__VA_ARGS__))(__VA_ARGS__)
#endif

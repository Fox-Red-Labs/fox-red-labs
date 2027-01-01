/* STM32 HAL VREFBUF on the chip's internal reference: HAL_SYSCFG_EnableVREFBUF, _DisableVREFBUF, _VREFBUF_VoltageScalingConfig, _TrimmingConfig and _HighImpedanceConfig.
   Included by stm32_hal_mspm0.c at the start of the ADC section, only when the program calls one of these names (build.sh passes -DFR_WANT_VREFBUF=1); without it every ADC memory
   reads VDDA, as before. Expectation: port/EXPECTATION-equivalents-2026-12-11.txt. Builds only until three board runs pass.

   What the chip has (SDK driverlib): the VREF block makes 2.5 V or 1.4 V (dl_vref.h), and every ADC conversion memory can name it as its reference (DL_ADC12_REFERENCE_VOLTAGE_INTREF,
   dl_adc12.h). The G5187 also needs the block's ADC enable bit (DL_VREF_enableInternalRefADC). The DAC12 (G3507 and G3519) reads VDDA or the VREF+ pad, and the block drives that
   pad while it is on, so the DAC takes the pad (DL_DAC12_VREF_SOURCE_VEREFP_VSSA).
   What the layer does: ST's scale 1 on the STM32G4 is 2.5 V, which the chip has. Enable turns the block on at 2.5 V and every ADC memory (single, sequence, DMA, timer-triggered, injected:
   all go through HAL_ADC_ConfigChannel's one reference constant, FR_ADC_REF) reads it, so a program that computes volts as raw * 2.5 / 4095 gets right numbers. Memories already
   configured are rewritten at once. The 2.048 V and 2.9 V scales, and any family but the G4, return HAL_ERROR: rescaling counts in software would be wrong on the paths that hand raw
   counts to the program (the G5187's hardware DMA, LL data register reads), and 2.9 V would clip every input from 2.5 V up without a word. HIGH_IMPEDANCE_ENABLE means an outside
   reference on VREF+: the internal one is switched off and the ADC reads the pad (DL_ADC12_REFERENCE_VOLTAGE_EXTREF); VREF- must be on ground. */
#define FR_VB_MEMS 16u                                /* the layer's ranks 1 to 16 */
static uint8_t g_vb_on, g_vb_hiz, g_vb_own;
static uint32_t g_vb_scale;                           /* ST's reset value is scale 0 */
static uint32_t fr_vb_adc_sel(void) { return g_vb_hiz ? DL_ADC12_REFERENCE_VOLTAGE_EXTREF : g_vb_on ? DL_ADC12_REFERENCE_VOLTAGE_INTREF : DL_ADC12_REFERENCE_VOLTAGE_VDDA; }
#define FR_ADC_REF fr_vb_adc_sel()
#ifdef DAC0_BASE
uint32_t fr_vref_dac_src(void) { return (g_vb_on || g_vb_hiz) ? (uint32_t)DL_DAC12_VREF_SOURCE_VEREFP_VSSA : (uint32_t)DL_DAC12_VREF_SOURCE_VDDA_VSSA; }
#endif
static void fr_vb_mems(ADC12_Regs *a, uint32_t sel) {
  uint32_t i; bool en;
  if (!DL_ADC12_isPowerEnabled(a)) return;            /* a powered-down ADC is configured again by HAL_ADC_Init and ConfigChannel with the new reference */
  en = DL_ADC12_isConversionsEnabled(a);
  if (en) DL_ADC12_disableConversions(a);
  for (i = 0; i < FR_VB_MEMS; i++) a->ULLMEM.MEMCTL[i] = (a->ULLMEM.MEMCTL[i] & ~(uint32_t)ADC12_MEMCTL_VRSEL_MASK) | sel;
  if (en) DL_ADC12_enableConversions(a);
}
static void fr_vb_apply(void) {
  uint32_t sel = fr_vb_adc_sel();
  fr_vb_mems(ADC0, sel);
#ifdef ADC1_BASE
  fr_vb_mems(ADC1, sel);
#endif
#ifdef DAC0_BASE
  if (DL_DAC12_isPowerEnabled(DAC0)) {
    bool en = DL_DAC12_isEnabled(DAC0);
    if (en) DL_DAC12_disable(DAC0);
    DL_DAC12_setReferenceVoltageSource(DAC0, (DL_DAC12_VREF_SOURCE)fr_vref_dac_src());
    if (en) DL_DAC12_enable(DAC0);
  }
#endif
}
static HAL_StatusTypeDef fr_vb_hw(void) {            /* the VREF block follows the state: internal 2.5 V when on and not high impedance, else off (when the layer turned it on) */
  uint32_t i;
  if (g_vb_hiz || !g_vb_on) {
    if (g_vb_own) {
#if defined(VREF_SYS_INT_ADC_REF) && (VREF_SYS_INT_ADC_REF == 1)
      DL_VREF_disableInternalRefADC(VREF);
#endif
      DL_VREF_disableInternalRef(VREF); g_vb_own = 0;
    }
    return HAL_OK;
  }
  DL_VREF_enablePower(VREF); delay_cycles(FR_PWREN_CYCLES);
  { DL_VREF_Config vc = { .vrefEnable = DL_VREF_ENABLE_ENABLE, .bufConfig = DL_VREF_BUFCONFIG_OUTPUT_2_5V, .shModeEnable = DL_VREF_SHMODE_DISABLE, .holdCycleCount = DL_VREF_HOLD_MIN, .shCycleCount = DL_VREF_SH_MIN };
    DL_VREF_configReference(VREF, &vc); }
#if defined(VREF_SYS_INT_ADC_REF) && (VREF_SYS_INT_ADC_REF == 1)
  DL_VREF_enableInternalRefADC(VREF);
#endif
  g_vb_own = 1;
  for (i = 0; i < 200000u && DL_VREF_getStatus(VREF) == DL_VREF_CTL1_READY_NOTRDY; i++) { }
  return i < 200000u ? HAL_OK : HAL_TIMEOUT;
}
HAL_StatusTypeDef HAL_SYSCFG_EnableVREFBUF(void) {
  HAL_StatusTypeDef s;
  if (FR_VREFBUF_MV(g_vb_scale) != 2500u) return HAL_ERROR;                  /* 2.048 V, 2.9 V and families with no known table: the chip has no such reference */
  g_vb_on = 1; s = fr_vb_hw();
  if (s != HAL_OK) { g_vb_on = 0; fr_vb_hw(); return s; }
  fr_vb_apply(); return HAL_OK;
}
void HAL_SYSCFG_DisableVREFBUF(void) { g_vb_on = 0; fr_vb_hw(); fr_vb_apply(); }
void HAL_SYSCFG_VREFBUF_VoltageScalingConfig(uint32_t s) { g_vb_scale = s; }   /* takes effect at the next Enable, as the buffer's scale bits do in ST */
void HAL_SYSCFG_VREFBUF_TrimmingConfig(uint32_t t) { (void)t; }               /* the chip's reference is factory trimmed; dl_vref.h has no trim register */
void HAL_SYSCFG_VREFBUF_HighImpedanceConfig(uint32_t m) { g_vb_hiz = (uint8_t)(m == SYSCFG_VREFBUF_HIGH_IMPEDANCE_ENABLE); fr_vb_hw(); fr_vb_apply(); }

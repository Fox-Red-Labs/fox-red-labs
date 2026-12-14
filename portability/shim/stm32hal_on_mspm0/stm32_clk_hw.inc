/* The chip side of the clock layer: which MSPM0 clock sets up what the chip can make, and the safe order to switch to it.
 * Included by stm32_hal_rcc.inc (so by stm32_hal_compat.c). Names checked against the MSPM0 SDK 2.11.00.07 DriverLib headers
 * (m0p/sysctl/dl_sysctl_*.h). The MSPM33C321A branch is checked against the MSPM33 SDK 1.04.00.00 header only.
 *
 * Families (DeviceFamily_PARENT):
 *   G (G1X0X_G3X0X = G3507, GX51X = G3519, G518X = G5187, G352X, G511X, GX218_GX207): SYSOSC 32 or 4 MHz, SYSPLL to 80 MHz, MCLK divider
 *     for SYSOSC, ULPCLK divider (ULPCLK stays at or under 40 MHz), HFXT, LFCLK.
 *   L1306 (L11XX_L13XX), L111X: SYSOSC 32 or 4 MHz, MCLK divider, LFCLK. No PLL, no HFXT. 32 MHz at most.
 *   L2228 (L122X_L222X), L211X: the same plus HFXT.
 *   C1104 (C110X): SYSOSC 24 MHz only, MCLK divider, LFCLK. 24 MHz at most. C1105 and C1106 have the 32 and 4 MHz SYSOSC.
 *   MSPM33C321A (M33): SYSPLL, HFXT, 160 MHz class; see the M33 branch.
 */
#include "stm32_clk_plan.inc"

#ifdef FR_HW_NO_MDIV
#define HW_MDIV_OFF() ((void)0)
#define HW_MDIV_SET(n) ((void)(n))
#else
#define HW_MDIV_OFF() DL_SYSCTL_setMCLKDivider(DL_SYSCTL_MCLK_DIVIDER_DISABLE)
#define HW_MDIV_SET(n) DL_SYSCTL_setMCLKDivider((DL_SYSCTL_MCLK_DIVIDER)((n) - 1u))   /* the enumerators are the divider minus one */
#endif
#ifdef FR_HW_M33
#define HW_ULP_1 DL_SYSCTL_ULPCLK_DIV_1_DIV_1_DIV_1
#define HW_ULP_2 DL_SYSCTL_ULPCLK_DIV_1_DIV_2_DIV_2   /* the middle field is the UART's divider and the last one the LFCLK-capable timers': 1_1_2 left the UART at MCLK (logs/mspm33c321a/ulpclk-divider-uart-probe.log) */
#else
#define HW_ULP_1 DL_SYSCTL_ULPCLK_DIV_1
#define HW_ULP_2 DL_SYSCTL_ULPCLK_DIV_2
#endif
#ifdef FR_HW_NO_WAITSTATE
#define HW_SET_WAIT(f) ((void)(f))
#else
#define HW_SET_WAIT(f) DL_SYSCTL_setFlashWaitState((DL_SYSCTL_FLASH_WAIT_STATE)(hw_wait_states(f) << 8))   /* DL_SYSCTL_FLASH_WAIT_STATE_n is n << 8 */
#endif

#ifdef FR_HW_PLL
static DL_SYSCTL_SYSPLL_INPUT_FREQ hw_pll_band(uint32_t loop_hz) {
  return loop_hz < 8000000u ? DL_SYSCTL_SYSPLL_INPUT_FREQ_4_8_MHZ : loop_hz < 16000000u ? DL_SYSCTL_SYSPLL_INPUT_FREQ_8_16_MHZ :
         loop_hz < 32000000u ? DL_SYSCTL_SYSPLL_INPUT_FREQ_16_32_MHZ : DL_SYSCTL_SYSPLL_INPUT_FREQ_32_48_MHZ;
}
/* TI's SYSPLL_ERR_01 workaround, as SysConfig generates it: measure the PLL against SYSOSC with the frequency clock counter. */
static int hw_pll_locked(uint32_t expect_x1000) {
#ifdef FR_HW_NO_FCC
  (void)expect_x1000; { uint32_t g = 0; while ((DL_SYSCTL_getClockStatus() & SYSCTL_CLKSTATUS_SYSPLLGOOD_MASK) != DL_SYSCTL_CLK_STATUS_SYSPLL_GOOD) if (++g > 200000u) return 0; } return 1;
#else
  uint32_t cnt[2];
  DL_SYSCTL_setFCCPeriods(DL_SYSCTL_FCC_TRIG_CNT_01);
  for (int k = 0; k < 2; k++) {
    #ifdef FR_HW_M33
    DL_SYSCTL_configFCC(DL_SYSCTL_FCC_TRIG_TYPE_RISE_RISE, DL_SYSCTL_FCC_TRIG_SOURCE_LFCLK, k ? DL_SYSCTL_FCC_CLOCK_SOURCE_SYSOSC : DL_SYSCTL_FCC_CLOCK_SOURCE_SYSPLLCLK0);
#else
    DL_SYSCTL_configFCC(DL_SYSCTL_FCC_TRIG_TYPE_RISE_RISE, DL_SYSCTL_FCC_TRIG_SOURCE_LFCLK, k ? DL_SYSCTL_FCC_CLOCK_SOURCE_SYSOSC : DL_SYSCTL_FCC_CLOCK_SOURCE_SYSPLLCLK2X);
#endif
    uint32_t guard = 0;
    DL_SYSCTL_startFCC();
    while (DL_SYSCTL_isFCCDone() == 0) { delay_cycles(977); if (++guard > 65u) return 0; }   /* about 2 ms; one LFCLK cycle is 977 cycles at 32 MHz. A counter that never finishes holds a stale value: it must not certify the PLL */
    cnt[k] = DL_SYSCTL_readFCC();
  }
  if (cnt[1] == 0) return 0;
  uint32_t ratio = (uint32_t)(((uint64_t)cnt[0] * 1000u) / cnt[1]);
  return ratio > expect_x1000 - expect_x1000 * 3u / 1000u && ratio < expect_x1000 + expect_x1000 * 3u / 1000u;
#endif
}
#endif

static void hw_osc_to(int lo) {
#ifdef FR_HW_SYSOSC_LO
  if ((lo ? 1 : 0) == hw_osc_lo) return;
  HW_MDIV_OFF();                                                  /* the DriverLib rule: MDIV off before the SYSOSC frequency changes */
  DL_SYSCTL_setSYSOSCFreq(lo ? DL_SYSCTL_SYSOSC_FREQ_4M : DL_SYSCTL_SYSOSC_FREQ_BASE);
  delay_cycles(lo ? 64u : 512u);                                 /* gear shift: a few microseconds */
  hw_osc_lo = lo ? 1 : 0;
#else
  (void)lo;
#endif
}

/* Switch the chip to a plan. Order: up (PLL): SYSOSC at 32 MHz, MDIV off, ULPCLK divider, flash wait states, PLL on and checked, then MCLK
   from the PLL. Down: MCLK back to SYSOSC first, then PLL off, then divider and frequency. Returns 0 when the plan runs, 1 when the PLL
   would not lock and 32 MHz SYSOSC runs instead. */
static int hw_apply(const fr_hw_plan_t *p) {
  int rc = 0;
  uint32_t cpsr_dummy = 0; (void)cpsr_dummy;
  /* 1. get to SYSOSC */
#ifndef FR_HW_NO_LF
  if (hw_cur.kind == HW_LFCLK) { DL_SYSCTL_switchMCLKfromLFCLKtoSYSOSC(); }
#endif
#ifdef FR_HW_HFXT
  if (hw_cur.kind == HW_HFXT || hw_cur.kind == HW_PLL) {
    DL_SYSCTL_switchMCLKfromHSCLKtoSYSOSC();
#ifdef FR_HW_PLL
    if (hw_cur.kind == HW_PLL) DL_SYSCTL_disableSYSPLL();
#endif
    if (hw_cur.kind == HW_HFXT) DL_SYSCTL_disableHFXT();
  }
#endif
  hw_cur.kind = hw_osc_lo ? HW_OSC_LO : HW_OSC_HI; hw_cur.mdiv = 1;
#ifdef FR_HW_ULPDIV
  DL_SYSCTL_setULPCLKDivider(HW_ULP_1);
#endif
  /* 2. the new clock */
  fr_hw_plan_t q = *p;
  switch (q.kind) {
  case HW_OSC_HI: case HW_OSC_LO:
    hw_osc_to(q.kind == HW_OSC_LO);
    HW_MDIV_OFF();
    if (q.mdiv > 1) HW_MDIV_SET(q.mdiv);
    break;
#ifndef FR_HW_NO_LF
  case HW_LFCLK:
    HW_MDIV_OFF();
    DL_SYSCTL_switchMCLKfromSYSOSCtoLFCLK(false);                 /* SYSOSC keeps running: the peripherals that use it keep their clock */
    break;
#endif
#ifdef FR_HW_PLL
  case HW_PLL: {
    hw_osc_to(0);
    HW_MDIV_OFF();
    uint32_t loop = 32000000u / q.pdiv;
#ifdef FR_HW_M33      /* CLK0 is MCLK's PLL source: VCO = SYSOSC / pdiv * (q + 1), CLK0 = VCO / (2 * (r + 1)); the SDK's own 160 MHz setup is q 9, r 0 */
    DL_SYSCTL_SYSPLLConfig cfg = {
      .inputFreq = hw_pll_band(loop), .rDivClk2x = 0, .rDivClk1 = 0, .rDivClk0 = q.r,
      .enableCLK2x = DL_SYSCTL_SYSPLL_CLK2X_DISABLE, .enableCLK1 = DL_SYSCTL_SYSPLL_CLK1_DISABLE, .enableCLK0 = DL_SYSCTL_SYSPLL_CLK0_ENABLE,
      .sysPLLMCLK = DL_SYSCTL_SYSPLL_MCLK_CLK0, .sysPLLRef = DL_SYSCTL_SYSPLL_REF_SYSOSC, .qDiv = q.q,
      .pDiv = q.pdiv == 1 ? DL_SYSCTL_SYSPLL_PDIV_1 : q.pdiv == 2 ? DL_SYSCTL_SYSPLL_PDIV_2 : q.pdiv == 4 ? DL_SYSCTL_SYSPLL_PDIV_4 : DL_SYSCTL_SYSPLL_PDIV_8 };
#else
    DL_SYSCTL_SYSPLLConfig cfg = {
      .inputFreq = hw_pll_band(loop), .rDivClk2x = q.r, .rDivClk1 = 0, .rDivClk0 = 0,
      .enableCLK2x = DL_SYSCTL_SYSPLL_CLK2X_ENABLE, .enableCLK1 = DL_SYSCTL_SYSPLL_CLK1_DISABLE, .enableCLK0 = DL_SYSCTL_SYSPLL_CLK0_DISABLE,
      .sysPLLMCLK = DL_SYSCTL_SYSPLL_MCLK_CLK2X, .sysPLLRef = DL_SYSCTL_SYSPLL_REF_SYSOSC, .qDiv = q.q,
      .pDiv = q.pdiv == 1 ? DL_SYSCTL_SYSPLL_PDIV_1 : q.pdiv == 2 ? DL_SYSCTL_SYSPLL_PDIV_2 : q.pdiv == 4 ? DL_SYSCTL_SYSPLL_PDIV_4 : DL_SYSCTL_SYSPLL_PDIV_8 };
#endif
    HW_SET_WAIT(q.mclk);
    DL_SYSCTL_setULPCLKDivider(q.mclk > 32000000u ? HW_ULP_2 : HW_ULP_1);   /* before the clock rises */
    DL_SYSCTL_disableSYSPLL();
    DL_SYSCTL_configSYSPLL(&cfg);
    uint32_t expect = (uint32_t)(((uint64_t)q.mclk * 1000u) / 32000000u), tries = 0;
    while (!hw_pll_locked(expect)) {
      if (++tries > 4u) { rc = 1; break; }
      DL_SYSCTL_disableSYSPLL(); DL_SYSCTL_enableSYSPLL();
      uint32_t g = 0; while ((DL_SYSCTL_getClockStatus() & SYSCTL_CLKSTATUS_SYSPLLGOOD_MASK) != DL_SYSCTL_CLK_STATUS_SYSPLL_GOOD) if (++g > 200000u) break;
    }
    if (rc) { DL_SYSCTL_disableSYSPLL(); DL_SYSCTL_setULPCLKDivider(HW_ULP_1); q.kind = HW_OSC_HI; q.mdiv = 1; q.mclk = q.ulp = FR_HW_OSC_HI_HZ; break; }
#ifdef FR_HW_M33
    DL_SYSCTL_disablePLLDivider();
#endif
    DL_SYSCTL_switchMCLKfromSYSOSCtoHSCLK(DL_SYSCTL_HSCLK_SOURCE_SYSPLL);
#ifdef FR_HW_M33
    DL_SYSCTL_setHSCLKSource(DL_SYSCTL_HSCLK_SOURCE_SYSPLL);
#endif
    break; }
#endif
#ifdef FR_HFXT_HZ
  case HW_HFXT: {
    HW_MDIV_OFF();
#ifdef FR_HFXT_PINCM_IN
    DL_GPIO_initPeripheralAnalogFunction(FR_HFXT_PINCM_IN); DL_GPIO_initPeripheralAnalogFunction(FR_HFXT_PINCM_OUT);   /* the crystal's two pins: set them for the board */
#endif
    DL_SYSCTL_HFXT_RANGE rg = FR_HFXT_HZ < 8000000u ? DL_SYSCTL_HFXT_RANGE_4_8_MHZ : FR_HFXT_HZ < 16000000u ? DL_SYSCTL_HFXT_RANGE_8_16_MHZ :
                              FR_HFXT_HZ < 32000000u ? DL_SYSCTL_HFXT_RANGE_16_32_MHZ : DL_SYSCTL_HFXT_RANGE_32_48_MHZ;
    DL_SYSCTL_setHFCLKSourceHFXTParams(rg, 48u, true);
    HW_SET_WAIT(FR_HFXT_HZ);
    DL_SYSCTL_switchMCLKfromSYSOSCtoHSCLK(DL_SYSCTL_HSCLK_SOURCE_HFCLK);
    break; }
#endif
  default: break;
  }
  hw_cur = q;
  return rc;
}

#ifdef SYSCTL_MCLKCFG_MDIV_MASK
#define HW_RD_MD(cfg) (((cfg) & SYSCTL_MCLKCFG_MDIV_MASK) >> SYSCTL_MCLKCFG_MDIV_OFS)
#else
#define HW_RD_MD(cfg) 0u
#endif
#ifdef SYSCTL_MCLKCFG_UDIV_MASK
#define HW_RD_UD(cfg) (((cfg) & SYSCTL_MCLKCFG_UDIV_MASK) >> SYSCTL_MCLKCFG_UDIV_OFS)
#else
#define HW_RD_UD(cfg) 0u
#endif
/* Read the clock the chip came up with, so a program whose SysConfig file sets 80 MHz is not told 32. */
static void hw_read(uint32_t *mclk, uint32_t *ulp) {
  uint32_t cfg = SYSCTL->SOCLOCK.MCLKCFG, f;
#ifdef SYSCTL_MCLKCFG_USELFCLK_MASK
  if (cfg & SYSCTL_MCLKCFG_USELFCLK_MASK) { *mclk = *ulp = FR_HW_LF_HZ; hw_cur.kind = HW_LFCLK; hw_cur.mclk = hw_cur.ulp = *mclk; return; }
#endif
  uint32_t osc = (SYSCTL->SOCLOCK.CLKSTATUS & SYSCTL_CLKSTATUS_SYSOSCFREQ_MASK) == SYSCTL_CLKSTATUS_SYSOSCFREQ_SYSOSC4M ? FR_HW_OSC_LO_HZ : FR_HW_OSC_HI_HZ;
#ifdef FR_HW_SYSOSC_24
  osc = FR_HW_OSC_HI_HZ;
#endif
  hw_osc_lo = osc == FR_HW_OSC_LO_HZ;
#if defined(FR_HW_PLL) && defined(SYSCTL_MCLKCFG_USEHSCLK_MASK)
  if (cfg & SYSCTL_MCLKCFG_USEHSCLK_MASK) {
    if (SYSCTL->SOCLOCK.HSCLKCFG & SYSCTL_HSCLKCFG_HSCLKSEL_MASK) {
#ifdef FR_HFXT_HZ
      f = FR_HFXT_HZ; hw_cur.kind = HW_HFXT;
#else
      f = FR_CPUCLK_BOOT_HZ_DEFAULT;       /* HFCLK source of unknown frequency: assume the SysConfig default */
#endif
    } else {
      uint32_t pd = 1u << ((SYSCTL->SOCLOCK.SYSPLLCFG1 & SYSCTL_SYSPLLCFG1_PDIV_MASK) >> SYSCTL_SYSPLLCFG1_PDIV_OFS);
      uint32_t qd = ((SYSCTL->SOCLOCK.SYSPLLCFG1 & SYSCTL_SYSPLLCFG1_QDIV_MASK) >> SYSCTL_SYSPLLCFG1_QDIV_OFS) + 1u;
#ifdef FR_HW_M33
      uint32_t rd = ((SYSCTL->SOCLOCK.SYSPLLCFG0 & SYSCTL_SYSPLLCFG0_RDIVCLK0_MASK) >> SYSCTL_SYSPLLCFG0_RDIVCLK0_OFS) + 1u;
      f = (uint32_t)(((uint64_t)osc / pd * qd) / (2u * rd)); hw_cur.kind = HW_PLL;
#else
      uint32_t rd = ((SYSCTL->SOCLOCK.SYSPLLCFG0 & SYSCTL_SYSPLLCFG0_RDIVCLK2X_MASK) >> SYSCTL_SYSPLLCFG0_RDIVCLK2X_OFS) + 1u;
      f = (uint32_t)(((uint64_t)osc / pd * qd * 2u) / rd); hw_cur.kind = HW_PLL;
#endif
    }
    *mclk = f; *ulp = hw_ulp_for(f);
    { uint32_t ud = HW_RD_UD(cfg); *ulp = ud ? f / (ud + 1u) : f; }
    hw_cur.mclk = *mclk; hw_cur.ulp = *ulp; hw_cur.mdiv = 1; return;
  }
#endif
  { uint32_t md = HW_RD_MD(cfg); f = osc / (md + 1u); }
  *mclk = f; *ulp = f;
  /* MCLK on SYSOSC: the ULPCLK divider does not act, whatever MCLKCFG.UDIV holds (its reset value is divide by 2), so ULPCLK = MCLK
     (MSPM0 G-Series TRM SLAU846G, section 2.3.2.3 and the MCLKCFG.UDIV field text). Halving here told a program that never ran TI's
     SysConfig clock set-up that ULPCLK was 16 MHz: ST's UART_Printf then sent 9600 baud at 19200 on the LP-MSPM0G5187. */
#if defined(FR_HW_ULPDIV) && defined(FR_HW_M33)   /* the MSPM33 has its own manual and a three-field divider: left as it was, not measured here */
  { uint32_t ud = HW_RD_UD(cfg); if (ud) *ulp = f / (ud + 1u); }
#endif
  hw_cur.kind = hw_osc_lo ? HW_OSC_LO : HW_OSC_HI; hw_cur.mdiv = (uint8_t)(HW_RD_MD(cfg) + 1u); hw_cur.mclk = *mclk; hw_cur.ulp = *ulp;
}

/* CLK_OUT (ST's MCO). The pin is the first of these this device has; a board file can set FR_MCO_PINCM and FR_MCO_PF. */
#ifndef FR_MCO_PINCM
#if defined(IOMUX_PINCM20_PF_SYSCTL_CLK_OUT)
#define FR_MCO_PINCM IOMUX_PINCM20          /* PA9 on the G devices */
#define FR_MCO_PF IOMUX_PINCM20_PF_SYSCTL_CLK_OUT
#elif defined(IOMUX_PINCM14_PF_SYSCTL_CLK_OUT)
#define FR_MCO_PINCM IOMUX_PINCM14
#define FR_MCO_PF IOMUX_PINCM14_PF_SYSCTL_CLK_OUT
#elif defined(IOMUX_PINCM6_PF_SYSCTL_CLK_OUT)
#define FR_MCO_PINCM IOMUX_PINCM6
#define FR_MCO_PF IOMUX_PINCM6_PF_SYSCTL_CLK_OUT
#endif
#endif

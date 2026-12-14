/* The conversions between ST's clock arithmetic and the chip's: pure integer maths on fr_clk, no registers, so the host can test it
 * (test/clk_math_host.c). Included by stm32_hal_rcc.inc. */
static uint32_t bel(uint32_t believed, uint32_t real) { return (fr_clk.policy == 0 && believed) ? believed : real; }
__attribute__((unused)) static uint32_t one(uint32_t d) { return d ? d : 1u; }

uint32_t fr_clk_hclk(void)   { return bel(fr_clk.b_hclk, fr_clk.mclk); }
uint32_t fr_clk_sysclk(void) { return bel(fr_clk.b_sys, fr_clk.mclk); }
uint32_t fr_clk_pclk1(void)  { return bel(fr_clk.b_pclk1, fr_clk.ulp); }
uint32_t fr_clk_pclk2(void)  { return bel(fr_clk.b_pclk2, fr_clk.ulp); }

uint32_t fr_clk_scale_cpu(uint32_t cycles) {          /* cycles of the believed HCLK as cycles of the real CPUCLK */
  uint32_t b = bel(fr_clk.b_hclk, fr_clk.mclk);
  return b == fr_clk.mclk ? cycles : (uint32_t)(((uint64_t)cycles * fr_clk.mclk + b / 2u) / b);
}

/* ---- what ST's register values mean on this chip ---- */
uint32_t fr_clk_i2c_tpr(uint32_t clockSpeed, uint32_t timing) {      /* the I2C timer period for the speed ST asked for */
  uint32_t hz = clockSpeed;
  if (!hz && timing) {                                       /* G0 and G4: Timing = PRESC, SCLDEL, SDADEL, SCLH, SCLL; speed = kernel clock / ((PRESC + 1) * (SCLH + SCLL + 2)) */
    uint32_t presc = (timing >> 28) & 15u, sclh = (timing >> 8) & 255u, scll = timing & 255u;
    uint32_t k = (fr_clk.policy == 0 && !fr_clk.b_pclk1) ? fr_clk.hsi / one(fr_clk.hsi_div) : fr_clk_pclk1();   /* a program that set no clock runs on ST's reset clock, HSI */
    hz = k / ((presc + 1u) * (sclh + scll + 2u));
  }
  if (!hz) hz = 100000u;
  if (hz > 1000000u) hz = 1000000u;
  uint32_t n = fr_clk.ulp / (10u * hz);                      /* SCL = clock / (10 * (TPR + 1)) */
  n = n ? n - 1u : 0u;
  return n > 127u ? 127u : n;
}
/* Which clock feeds the SPI block's divider with BUSCLK selected. Measured, not read from a manual:
 *   G3519 (SPI1) and G5187 (UC3): MCLK. For the G5187 the data sheet agrees: UC2 and UC3 are in PD1, whose bus clock is MCLK (SLVSJB5B, section 8.22.1, Table 8-11). At ST's 64 MHz set-up (MCLK 64, ULPCLK 32) the divider for 1 Mbit/s on ULPCLK gave 1.58 and 1.67 Mbit/s.
 *   G3507 and the L and C parts: ULPCLK (equal to MCLK there up to 32 MHz; the G3507 case is unmeasured above that).
 *   L2228: its self-test reads 0.80 of the target; the cause is not known here (not measured by this agent), so it stays on ULPCLK. */
#if defined(__MSPM0G3519__) || defined(__MSPM0G5187__)
#define FR_SPI_CLOCK_HZ() (fr_clk.mclk)
#else
#define FR_SPI_CLOCK_HZ() (fr_clk.ulp)
#endif
uint32_t fr_clk_spi_scr(uint32_t pre) {                      /* serial clock = FR_SPI_CLOCK_HZ() / (2 * (SCR + 1)); ST's bit rate is its bus clock over its prescaler */
  uint32_t spi = FR_SPI_CLOCK_HZ();                          /* the SPI block's functional clock, per chip (below) */
  uint64_t b = bel(fr_clk.b_pclk1, spi);
  if (!pre) pre = 8u;
  uint64_t scr = ((uint64_t)spi * pre + 2u * b - 1u) / (2u * b);   /* rounded up: never faster than ST's rate */
  scr = scr ? scr - 1u : 0u;
  return scr > 1023u ? 1023u : (uint32_t)scr;
}
void fr_clk_tim_scale_for(uint32_t real, uint32_t *num, uint32_t *den) {   /* real timer count rate over believed: ST's counts times num / den are the chip's counts */
  uint32_t b = fr_clk.policy == 0 ? fr_clk.b_tim1 : 0u;
  if (!b) { *num = *den = 1u; return; }
  *num = real; *den = b;
  if (*num == *den) *num = *den = 1u;
}
void fr_clk_tim_counts(uint32_t num, uint32_t den, uint32_t *pre, uint32_t *per, uint32_t arr) {   /* new prescaler total and period for ST's (pre, arr) */
  uint64_t p0 = *pre;
  uint64_t T = (p0 * ((uint64_t)arr + 1u) * num + den / 2u) / den;      /* the chip's counts for ST's period */
  uint64_t p = (p0 * num + den / 2u) / den;
  if (!p) p = 1;
  if (T < 1) T = 1;
  if (p > 2048u) p = 2048u;
  uint64_t n = (T + p / 2u) / p;
  if (n > 65536u) { p = (T + 65535u) / 65536u; if (p > 2048u) p = 2048u; n = T / p; if (n > 65536u) n = 65536u; }
  if (!n) n = 1;
  *pre = (uint32_t)p; *per = (uint32_t)(n - 1u);
}

/* Host test of the clock conversions (stm32_clk_math.inc): what the layer writes for ST's numbers, for a program that believes 64 MHz on
 * a chip that runs 64, 32 or 24 MHz. Prints one line per case and "FAIL" for any that misses; exit code 1 on a miss. No board involved.
 *   test/clk_math_host.sh */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef int HAL_StatusTypeDef;
#include "../stm32_hal_rcc.h"
fr_clk_t fr_clk;
#include "../stm32_clk_math.inc"
static int bad;
#define CHECK(c, ...) do { int ok_ = (c); printf("%s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) bad++; } while (0)
static void setup(uint32_t real, uint32_t ulp, uint32_t believed) {
  memset(&fr_clk, 0, sizeof fr_clk);
  fr_clk.mclk = real; fr_clk.ulp = ulp; fr_clk.b_sys = fr_clk.b_hclk = believed; fr_clk.b_pclk1 = fr_clk.b_pclk2 = believed; fr_clk.b_tim1 = fr_clk.b_tim2 = believed;
}
static double timer_s(uint32_t real, uint32_t psc, uint32_t arr, uint32_t believed) {     /* seconds per update the chip gives for ST's psc and arr */
  uint32_t num, den, P1 = psc + 1u, per = arr;
  fr_clk_tim_scale_for(real, &num, &den);
  if (num != den) fr_clk_tim_counts(num, den, &P1, &per, arr);
  if (P1 > 2048u) { uint64_t t = (uint64_t)P1 * (per + 1u); per = (uint32_t)(t / 2048u) - 1u; P1 = 2048u; }
  (void)believed;
  return (double)P1 * (per + 1u) / real;
}
int main(void) {
  static const struct { uint32_t real, ulp; } chips[] = { { 64000000, 32000000 }, { 32000000, 32000000 }, { 24000000, 24000000 }, { 80000000, 40000000 } };
  for (unsigned c = 0; c < 4; c++) {
    uint32_t real = chips[c].real;
    setup(real, chips[c].ulp, 64000000);
    printf("-- chip %u Hz, program believes 64000000\n", (unsigned)real);
    /* ST's 100 ms at 64 MHz: prescaler 6399, period 999 (CubeMX); 1 s: 63999 and 999; 10 us: 0 and 639; PWM 20 kHz: 0 and 3199 */
    static const struct { uint32_t psc, arr; double s; } t[] = { { 6399, 999, 0.1 }, { 63999, 999, 1.0 }, { 0, 639, 10e-6 }, { 0, 3199, 50e-6 }, { 63, 999, 1e-3 } };
    for (unsigned i = 0; i < 5; i++) {
      double got = timer_s(real, t[i].psc, t[i].arr, 64000000), err = (got - t[i].s) / t[i].s;
      CHECK(err > -0.02 && err < 0.02, "timer psc %u arr %u wants %g s, chip gives %g s (%+.2f%%)", (unsigned)t[i].psc, (unsigned)t[i].arr, t[i].s, got, err * 100);
    }
    /* SPI: prescaler 64 of a 64 MHz bus is 1 MHz; prescaler 4 is 16 MHz */
    uint32_t scr = fr_clk_spi_scr(64), hz = FR_SPI_CLOCK_HZ() / (2u * (scr + 1u));
    CHECK(hz <= 1000000u && hz >= 900000u, "SPI prescaler 64: SCR %u, bit rate %u Hz (want 1000000, never above)", (unsigned)scr, (unsigned)hz);
    scr = fr_clk_spi_scr(4); hz = FR_SPI_CLOCK_HZ() / (2u * (scr + 1u));
    CHECK(hz <= 16000000u, "SPI prescaler 4: SCR %u, bit rate %u Hz (want 16000000 or the chip's best below it)", (unsigned)scr, (unsigned)hz);
#ifdef __MSPM0G5187__      /* measured on the board: the SPI divider runs from MCLK, so 64 MHz MCLK / (2 * 32) = 1 MHz (the ULPCLK model gave SCR 15 and 1.67 Mbit/s) */
    if (real == 64000000u) CHECK(fr_clk_spi_scr(64) == 31u, "G5187 model: SCR for 1 MHz at MCLK 64 MHz is 31 (got %u)", (unsigned)fr_clk_spi_scr(64));
#endif
    /* I2C: ClockSpeed 100000 and 400000; the G0 Timing word 0x00303D5B (100 kHz at 16 MHz) read against a 16 MHz bus */
    uint32_t tpr = fr_clk_i2c_tpr(100000, 0), s = chips[c].ulp / (10u * (tpr + 1u));
    CHECK(s >= 90000u && s <= 101000u, "I2C 100 kHz: timer period %u gives %u Hz", (unsigned)tpr, (unsigned)s);
    tpr = fr_clk_i2c_tpr(400000, 0); s = chips[c].ulp / (10u * (tpr + 1u));
    CHECK(s >= 360000u && s <= 410000u, "I2C 400 kHz: timer period %u gives %u Hz", (unsigned)tpr, (unsigned)s);
    fr_clk.b_pclk1 = 16000000;
    tpr = fr_clk_i2c_tpr(0, 0x00303D5Bu); s = chips[c].ulp / (10u * (tpr + 1u));
    CHECK(s >= 90000u && s <= 115000u, "I2C Timing 0x00303D5B at 16 MHz: timer period %u gives %u Hz (ST's own figure: 104 kHz)", (unsigned)tpr, (unsigned)s);
    /* SysTick: 64000 cycles of the believed clock is 1 ms */
    fr_clk.b_hclk = 64000000;
    uint32_t cyc = fr_clk_scale_cpu(64000u);
    CHECK((uint64_t)cyc * 1000u / real == 1u || cyc == real / 1000u, "HAL_SYSTICK_Config(64000) becomes %u cycles = %.3f ms", (unsigned)cyc, cyc * 1000.0 / real);
  }
  /* no ST clock call yet: nothing is scaled */
  memset(&fr_clk, 0, sizeof fr_clk); fr_clk.mclk = fr_clk.ulp = 32000000;
  { uint32_t n, d; fr_clk_tim_scale_for(32000000, &n, &d); CHECK(n == d, "unconfigured clock: timer scale %u/%u", (unsigned)n, (unsigned)d); }
  CHECK(fr_clk_hclk() == 32000000u && fr_clk_scale_cpu(32000) == 32000u, "unconfigured: HCLK reads the real clock");
  { uint32_t tpr, s; fr_clk.hsi = 16000000; fr_clk.hsi_div = 1; tpr = fr_clk_i2c_tpr(0, 0x00303D5Bu); s = 32000000u / (10u * (tpr + 1u));
    CHECK(s >= 95000u && s <= 115000u, "no clock set: I2C Timing 0x00303D5B reads against ST's reset clock, HSI 16 MHz: period %u gives %u Hz", (unsigned)tpr, (unsigned)s); }
  /* policy 1: ST's register numbers are used as they are and the program is told the real clock */
  setup(32000000, 32000000, 64000000); fr_clk.policy = 1;
  { uint32_t n, d; fr_clk_tim_scale_for(32000000, &n, &d); CHECK(n == d && fr_clk_hclk() == 32000000u, "policy 1: HCLK %u, timer scale %u/%u", (unsigned)fr_clk_hclk(), (unsigned)n, (unsigned)d); }
  printf("%s\n", bad ? "FAILED" : "all ok"); return bad ? 1 : 0;
}

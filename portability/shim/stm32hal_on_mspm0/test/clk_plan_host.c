/* Host test of the clock planner (stm32_clk_plan.inc): for each request, what clock the chip is given and how.
 *   cc -D__MSPM0G3507__ -I<sdk>/source test/clk_plan_host.c -o plan && ./plan   (test/clk_plan_host.sh runs all six devices)
 * No board is involved: this checks the arithmetic only. Output: request -> kind, MCLK, ULPCLK, MDIV and the PLL numbers. */
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include "../stm32_clk_plan.inc"
int main(void) {
  static const uint32_t req[] = { 100000000, 80000000, 72000000, 64000000, 48000000, 40000000, 32000000, 24000000, 16000000, 12000000, 8000000, 4000000, 2000000, 1000000, 32768, 32000 };
  static const char *kn[] = { "SYSOSC32", "SYSOSC4", "PLL", "LFCLK", "HFXT" };
  printf("max %u Hz, PLL %s, ULPCLK divider %s, 4 MHz SYSOSC %s\n", (unsigned)FR_HW_MAX_HZ,
#ifdef FR_HW_PLL
  "yes",
#else
  "no",
#endif
#ifdef FR_HW_ULPDIV
  "yes",
#else
  "no",
#endif
#ifdef FR_HW_SYSOSC_LO
  "yes");
#else
  "no");
#endif
  for (unsigned i = 0; i < sizeof req / sizeof req[0]; i++) {
    fr_hw_plan_t p; hw_plan(req[i], &p);
    printf("%9u -> %-8s mclk %9u ulp %9u mdiv %2u", (unsigned)req[i], kn[p.kind], (unsigned)p.mclk, (unsigned)p.ulp, p.mdiv);
    if (p.kind == HW_PLL) printf("  pdiv %u mult %u r+1 %u vco %u", p.pdiv, p.q + 1u, p.r + 1u, (unsigned)(32000000u / p.pdiv * (p.q + 1u)));
    printf("\n");
  }
  return 0;
}

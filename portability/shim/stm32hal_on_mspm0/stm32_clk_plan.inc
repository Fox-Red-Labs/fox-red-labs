/* Which clocks each MSPM0 family can make, and the plan for a request: pure arithmetic, no registers (so a host compiler can test it:
 * test/clk_plan_host.c). Included by stm32_clk_hw.inc. Facts: SysConfig's clock validator (VCO 80 to 160 MHz, CLK2X = 2 * VCO / divider,
 * flash wait states 0 / 1 / 2 up to 24 / 48 / 80 MHz, ULPCLK at most 40 MHz) and the DriverLib sysctl headers of SDK 2.11.00.07. */
#include <ti/devices/DeviceFamily.h>

#if defined(__MSPM33C321A__) || defined(__MSPM33C321x__) || defined(DeviceFamily_MSPM33C321X)
#define FR_HW_M33 1
#endif

#ifndef FR_HW_M33
#if (DeviceFamily_PARENT == DeviceFamily_PARENT_MSPM0G1X0X_G3X0X) || (DeviceFamily_PARENT == DeviceFamily_PARENT_MSPM0GX51X) || \
    (DeviceFamily_PARENT == DeviceFamily_PARENT_MSPM0G352X) || (DeviceFamily_PARENT == DeviceFamily_PARENT_MSPM0G511X) || \
    (DeviceFamily_PARENT == DeviceFamily_PARENT_MSPM0G518X) || (DeviceFamily_PARENT == DeviceFamily_PARENT_MSPM0GX218_GX207)
#define FR_HW_PLL 1          /* SYSPLL and the HSCLK mux */
#define FR_HW_ULPDIV 1       /* ULPCLK divider */
#define FR_HW_HFXT 1
#define FR_HW_MAX_HZ 80000000u
#elif (DeviceFamily_PARENT == DeviceFamily_PARENT_MSPM0L122X_L222X) || (DeviceFamily_PARENT == DeviceFamily_PARENT_MSPM0L211X_L112X) || \
      (DeviceFamily_PARENT == DeviceFamily_PARENT_MSPM0H321X) || (DeviceFamily_PARENT == DeviceFamily_PARENT_MSPM0C1105_C1106)
#define FR_HW_HFXT 1
#define FR_HW_MAX_HZ 32000000u
#elif (DeviceFamily_PARENT == DeviceFamily_PARENT_MSPM0C110X)
#define FR_HW_SYSOSC_24 1    /* the only SYSOSC: 24 MHz */
#define FR_HW_MAX_HZ 24000000u
#else
#define FR_HW_MAX_HZ 32000000u       /* L11XX_L13XX, L111X */
#endif
#ifndef FR_HW_SYSOSC_24
#define FR_HW_SYSOSC_LO 1    /* 4 MHz SYSOSC */
#endif
#ifdef FR_HFXT_HZ            /* the board has an HFXT crystal of this frequency: opt in with -DFR_HFXT_HZ=40000000 */
#ifndef FR_HW_HFXT
#undef FR_HFXT_HZ
#endif
#endif
#endif /* !FR_HW_M33 */

#ifdef FR_HW_M33      /* MSPM33C321A: SYSOSC (32 or 4 MHz, no MCLK divider), SYSPLL, HFXT; no LFCLK switch, no flash wait-state call, no CLK_OUT call in the SDK 1.04 header */
#define FR_HW_PLL 1
#define FR_HW_ULPDIV 1
#define FR_HW_HFXT 1
#define FR_HW_MAX_HZ 80000000u   /* the SDK's SysConfig validator limit (wait states, PLL outputs); the part's own maximum is not checked here */
#define FR_HW_SYSOSC_LO 1
#define FR_HW_NO_MDIV 1
#define FR_HW_NO_LF 1
#define FR_HW_NO_WAITSTATE 1
#define FR_HW_NO_EXTCLK 1
#endif

#ifdef FR_HW_SYSOSC_24
#define FR_HW_OSC_HI_HZ 24000000u
#else
#define FR_HW_OSC_HI_HZ 32000000u
#endif
#define FR_HW_OSC_LO_HZ 4000000u
#define FR_HW_LF_HZ 32768u

#ifdef FR_HW_NO_MDIV
#define FR_HW_MDIV_MAX 1u
#else
#define FR_HW_MDIV_MAX 16u
#endif
enum { HW_OSC_HI = 0, HW_OSC_LO, HW_PLL, HW_LFCLK, HW_HFXT };
typedef struct { uint8_t kind, mdiv, q, r, pdiv; uint32_t mclk, ulp; } fr_hw_plan_t;   /* q is the multiplier-1 DriverLib wants, r the CLK2X divider-1, pdiv the divider (1, 2, 4, 8) */
static fr_hw_plan_t hw_cur = { HW_OSC_HI, 1, 0, 0, 0, FR_HW_OSC_HI_HZ, FR_HW_OSC_HI_HZ };
static uint8_t hw_osc_lo;       /* 1 = SYSOSC is at its low frequency now */

static uint32_t hw_ulp_for(uint32_t mclk) {
#ifdef FR_HW_ULPDIV
  return mclk > 32000000u ? mclk / 2u : mclk;       /* ULPCLK stays at or under 40 MHz; the half is taken above 32 MHz so the peripherals keep their 32 MHz-class ranges */
#else
  return mclk;
#endif
}
__attribute__((unused)) static uint32_t hw_wait_states(uint32_t f) { return f <= 24000000u ? 0u : f <= 48000000u ? 1u : 2u; }   /* the SysConfig rule: 0 up to 24 MHz, 1 up to 48, 2 up to 80 */

/* The clock to run for a request: the largest clock not above the request that the chip can make. An exact hit is taken from SYSOSC
   (and its divider) first, from the PLL when SYSOSC cannot make it. */
static int hw_plan(uint32_t target, fr_hw_plan_t *p) {
  uint32_t best = 0; int found = 0;
  if (target > FR_HW_MAX_HZ) target = FR_HW_MAX_HZ;
  memset(p, 0, sizeof *p);
#ifndef FR_HW_NO_LF
  if (target < 100000u) {                              /* the slow clocks: LFCLK is the only source that makes them */
    p->kind = HW_LFCLK; p->mdiv = 1; p->mclk = p->ulp = FR_HW_LF_HZ; return 0;
  }
#endif
  for (int lo = 0; lo <= 1; lo++) {
#ifndef FR_HW_SYSOSC_LO
    if (lo) break;
#endif
    uint32_t base = lo ? FR_HW_OSC_LO_HZ : FR_HW_OSC_HI_HZ;
    for (uint32_t n = 1; n <= FR_HW_MDIV_MAX; n++) {
      uint32_t f = base / n;
      if (base % n) continue;                            /* only exact divisions: 32/3 is not a clock this layer names */
      if (f <= target && f > best) { best = f; found = 1; p->kind = lo ? HW_OSC_LO : HW_OSC_HI; p->mdiv = (uint8_t)n; p->mclk = f; }
    }
  }
#ifdef FR_HW_PLL
  if (best != target) {                                 /* SYSOSC cannot make the request exactly: try the PLL (VCO 80 to 160 MHz, CLK2X = 2 * VCO / (r + 1)) */
    static const uint8_t pd[4] = { 2, 1, 4, 8 };
    uint32_t pbest = 0, pvco = 0; uint8_t pq = 0, pr = 0, ppd = 0; int pi = 9;
    for (int i = 0; i < 4; i++) {
      uint32_t ref = 32000000u / pd[i];
      if (ref < 4000000u) continue;
      for (uint32_t mult = 2; mult <= 127u; mult++) {
        uint32_t vco = ref * mult;
#ifdef FR_HW_M33
        if (vco < 160000000u || vco > 320000000u) continue;
#else
        if (vco < 80000000u || vco > 160000000u) continue;
#endif
        for (uint32_t r = 0; r < 16u; r++) {
#ifdef FR_HW_M33
          uint32_t out = vco / (2u * (r + 1u));                 /* CLK0, the output the MSPM33 uses for MCLK (TI's 160 MHz setup is VCO 320 MHz, r = 0) */
          if (vco % (2u * (r + 1u))) continue;
#else
          uint32_t v2 = vco * 2u, out = v2 / (r + 1u);          /* 32-bit arithmetic: vco is at most 160 MHz. The 64-bit divisions took seconds at a 16 MHz CPU clock (measured on the LP-MSPM0G3519) */
          if (v2 % (r + 1u)) continue;
#endif
          if (out > target) continue;
          if (out > pbest || (out == pbest && (i < pi || (i == pi && vco > pvco)))) { pbest = out; pvco = vco; pi = i; pq = (uint8_t)(mult - 1u); pr = (uint8_t)r; ppd = pd[i]; }   /* the largest clock, then the 16 MHz loop input, then the highest VCO (TI's 80 MHz set-up: loop 16 MHz, VCO 160) */
        }
      }
    }
    if (pbest > best) { best = pbest; found = 1; p->kind = HW_PLL; p->mdiv = 1; p->q = pq; p->r = pr; p->pdiv = ppd; p->mclk = pbest; }
  }
#endif
  if (!found) { p->kind = hw_osc_lo ? HW_OSC_LO : HW_OSC_HI; p->mdiv = FR_HW_MDIV_MAX; p->mclk = (hw_osc_lo ? FR_HW_OSC_LO_HZ : FR_HW_OSC_HI_HZ) / FR_HW_MDIV_MAX; }
  p->ulp = hw_ulp_for(p->mclk);
  return 0;
}


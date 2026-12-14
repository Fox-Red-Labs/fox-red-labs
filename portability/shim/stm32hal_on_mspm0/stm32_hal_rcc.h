/* STM32 RCC on MSPM0 clock hardware: the names, the state and the calls. Included by stm32_hal_mspm0.h before ST's generated names
 * (stm32_hal_names.h), so every constant below wins over the made-up one there. The ST-side values are ST's own meaning (a divider is
 * the divisor, a state is on or off); the chip side is in stm32_clk_hw.inc. Read CLOCKS.md first.
 *
 * Two clocks live here. The real one (fr_clk.mclk, fr_clk.ulp) is what the chip runs. The believed one (fr_clk.b_*) is what ST's own
 * arithmetic says the program configured. Time and bit rates are kept in the believed clock and converted at the register boundary.
 */
#ifndef STM32_HAL_RCC_H
#define STM32_HAL_RCC_H

/* ---- policies (compile-time default, run-time override) ---- */
#ifndef FR_CLK_POLICY
#define FR_CLK_POLICY 0     /* 0 = keep the time ST's program intended (default); 1 = keep ST's register numbers and report the real clock */
#endif

/* ---- which PLL fields the program's ST family has ----
   ST's examples declare RCC_OscInitTypeDef without clearing it and set only the fields of their own family. The layer's struct holds the fields of every
   family, so on a build for a named STM32F4 device the fields an F4 does not have (PLLMUL, PREDIV, HSIDiv, and PLLR on the parts without it) hold
   whatever was on the stack and must not be read. Without a device name every field is read, as before. */
#if defined(STM32F401xC) || defined(STM32F401xE) || defined(STM32F405xx) || defined(STM32F407xx) || defined(STM32F411xE) || defined(STM32F415xx) || \
    defined(STM32F417xx) || defined(STM32F427xx) || defined(STM32F429xx) || defined(STM32F437xx) || defined(STM32F439xx)
#define FR_OSC_F4 1
#define FR_OSC_HAS_PLLR 0
#elif defined(STM32F410Tx) || defined(STM32F410Cx) || defined(STM32F410Rx) || defined(STM32F412Cx) || defined(STM32F412Rx) || defined(STM32F412Vx) || \
    defined(STM32F412Zx) || defined(STM32F413xx) || defined(STM32F423xx) || defined(STM32F446xx) || defined(STM32F469xx) || defined(STM32F479xx)
#define FR_OSC_F4 1
#define FR_OSC_HAS_PLLR 1
#else
#define FR_OSC_F4 0
#define FR_OSC_HAS_PLLR 1
#endif
#define FR_OSC_PLLMUL(o) (FR_OSC_F4 ? 0u : (o)->PLL.PLLMUL)
#define FR_OSC_PLLR(o)   (FR_OSC_HAS_PLLR ? (o)->PLL.PLLR : 0u)
#define FR_OSC_HSIDIV(o) (FR_OSC_F4 ? 0u : (o)->HSIDiv)

/* ---- family defaults for the oscillator values ST code expects ---- */
#if defined(STM32F1) || defined(STM32F0) || defined(STM32F103xB) || defined(STM32F103xE) || defined(STM32F030x6) || defined(STM32F030x8) || defined(STM32F051x8) || defined(STM32F072xB)
#define FR_ST_HSI_DEFAULT 8000000u
#else
#define FR_ST_HSI_DEFAULT 16000000u
#endif
#ifdef HSI_VALUE
#define FR_ST_HSI_HZ ((uint32_t)(HSI_VALUE))
#else
#define FR_ST_HSI_HZ FR_ST_HSI_DEFAULT
#endif
#ifdef HSE_VALUE
#define FR_ST_HSE_HZ ((uint32_t)(HSE_VALUE))
#elif defined(FR_HSE_VALUE)
#define FR_ST_HSE_HZ ((uint32_t)(FR_HSE_VALUE))
#else
#define FR_ST_HSE_HZ 8000000u
#endif

/* ---- ST constants with a meaning here (bit masks where ST ORs them, the number itself where ST passes a divider) ---- */
#define RCC_OSCILLATORTYPE_NONE  0x00u
#define RCC_OSCILLATORTYPE_HSE   0x01u
#define RCC_OSCILLATORTYPE_HSI   0x02u
#define RCC_OSCILLATORTYPE_LSE   0x04u
#define RCC_OSCILLATORTYPE_LSI   0x08u
#define RCC_OSCILLATORTYPE_MSI   0x10u
#define RCC_OSCILLATORTYPE_HSI14 0x20u
#define RCC_OSCILLATORTYPE_HSI48 0x40u
#define RCC_OSCILLATORTYPE_CSI   0x80u
#define RCC_OSCILLATORTYPE_ALL   0xFFu
#define RCC_CLOCKTYPE_SYSCLK 0x1u
#define RCC_CLOCKTYPE_HCLK   0x2u
#define RCC_CLOCKTYPE_PCLK1  0x4u
#define RCC_CLOCKTYPE_PCLK2  0x8u
#define RCC_CLOCKTYPE_ALL    0xFu
#define RCC_HSE_OFF 0u
#define RCC_HSE_ON 1u
#define RCC_HSE_BYPASS 2u
#define RCC_HSI_OFF 0u
#define RCC_HSI_ON 1u
#define RCC_LSE_OFF 0u
#define RCC_LSE_ON 1u
#define RCC_LSE_BYPASS 2u
#define RCC_LSI_OFF 0u
#define RCC_LSI_ON 1u
#define RCC_MSI_OFF 0u
#define RCC_MSI_ON 1u
#define RCC_PLL_NONE 0u
#define RCC_PLL_OFF 1u
#define RCC_PLL_ON 2u
#define RCC_PLLSOURCE_NONE 0u
#define RCC_PLLSOURCE_HSI 1u
#define RCC_PLLSOURCE_HSE 2u
#define RCC_PLLSOURCE_MSI 3u
#define RCC_PLLSOURCE_HSI_DIV2 4u
#define RCC_SYSCLKSOURCE_HSI 0u
#define RCC_SYSCLKSOURCE_HSISYS 0u
#define RCC_SYSCLKSOURCE_HSE 1u
#define RCC_SYSCLKSOURCE_PLLCLK 2u
#define RCC_SYSCLKSOURCE_PLLRCLK 2u
#define RCC_SYSCLKSOURCE_LSI 3u
#define RCC_SYSCLKSOURCE_LSE 4u
#define RCC_SYSCLKSOURCE_MSI 5u
#define RCC_SYSCLKSOURCE_STATUS_HSI 0u
#define RCC_SYSCLKSOURCE_STATUS_HSISYS 0u
#define RCC_SYSCLKSOURCE_STATUS_HSE 1u
#define RCC_SYSCLKSOURCE_STATUS_PLLCLK 2u
#define RCC_SYSCLKSOURCE_STATUS_PLLRCLK 2u
#define RCC_SYSCLKSOURCE_STATUS_LSI 3u
#define RCC_SYSCLKSOURCE_STATUS_LSE 4u
#define RCC_SYSCLKSOURCE_STATUS_MSI 5u
#define RCC_HSICALIBRATION_DEFAULT 16u
#define RCC_FLAG_HSIRDY 1u
#define RCC_FLAG_HSERDY 2u
#define RCC_FLAG_PLLRDY 3u
#define RCC_FLAG_LSIRDY 4u
#define RCC_FLAG_LSERDY 5u
#define RCC_FLAG_MSIRDY 6u
#define RCC_PERIPHCLK_RTC     0x00000001u
#define RCC_PERIPHCLK_USART1  0x00000002u
#define RCC_PERIPHCLK_USART2  0x00000004u
#define RCC_PERIPHCLK_USART3  0x00000008u
#define RCC_PERIPHCLK_I2C1    0x00000010u
#define RCC_PERIPHCLK_I2C2    0x00000020u
#define RCC_PERIPHCLK_I2C3    0x00000040u
#define RCC_PERIPHCLK_ADC     0x00000080u
#define RCC_PERIPHCLK_TIM     0x00000100u
#define RCC_PERIPHCLK_I2S     0x00000200u
#define RCC_PERIPHCLK_LPTIM1  0x00000400u
#define RCC_PERIPHCLK_LPUART1 0x00000800u
#define RCC_PERIPHCLK_USB     0x00001000u
#define RCC_PERIPHCLK_CLK48   0x00002000u
#define RCC_PERIPHCLK_SDIO    0x00004000u
#define RCC_PERIPHCLK_UART4   0x00008000u
#define RCC_PERIPHCLK_UART5   0x00010000u
#define RCC_PERIPHCLK_TIM1    0x00020000u
#define RCC_PERIPHCLK_ADC12   0x00040000u
#define RCC_RTCCLKSOURCE_NONE 0u
#define RCC_RTCCLKSOURCE_LSE  1u
#define RCC_RTCCLKSOURCE_LSI  2u
#define RCC_RTCCLKSOURCE_HSE_DIV2 3u
#define RCC_RTCCLKSOURCE_HSE_DIV32 4u
#define RCC_MCO 0u
#define RCC_MCO1 0u
#define RCC_MCO2 1u
#define RCC_MCO1SOURCE_HSI 0u
#define RCC_MCO1SOURCE_HSE 1u
#define RCC_MCO1SOURCE_PLLCLK 2u
#define RCC_MCO1SOURCE_SYSCLK 3u
#define RCC_MCO1SOURCE_LSE 4u
#define RCC_MCO1SOURCE_LSI 5u
#define RCC_MCO1SOURCE_MSI 6u
#define RCC_MCO1SOURCE_HSI48 7u
#define RCC_MCO2SOURCE_SYSCLK 3u
#define RCC_MCO2SOURCE_HSE 1u
#define RCC_MCO2SOURCE_PLLCLK 2u
#define RCC_MCO2SOURCE_PLLI2SCLK 5u
#define RCC_MCOSOURCE_HSI 0u
#define RCC_MCOSOURCE_HSE 1u
#define RCC_MCOSOURCE_PLLCLK 2u
#define RCC_MCOSOURCE_SYSCLK 3u
#define RCC_MCOSOURCE_LSE 4u
#define RCC_MCOSOURCE_LSI 5u
#define RCC_MCOSOURCE_MSI 6u
#define RCC_MCOSOURCE_HSI48 7u
#define RCC_MCOSOURCE_PLLCLK_DIV2 2u
#define RCC_MCOSOURCE_HSE_DIV2 1u
#define RCC_MCOSOURCE_NONE 8u
#define RCC_MCOSOURCE_HSI14 0u

#include "stm32_hal_rcc_gen.h"   /* generated: dividers, multipliers, flash latency, and the clock-gate macros */

/* ---- RCC registers a program reads (RCC->CR, CFGR, BDCR, CSR): a shadow in RAM that the clock calls keep current. Writes by the program do nothing. ---- */
typedef struct { volatile uint32_t CR, CFGR, PLLCFGR, CIR, BDCR, CSR, ICSCR, CRRCR, CCIPR, CIER, CIFR, CICR, AHBENR, APBENR1, APBENR2, IOPENR, AHB1ENR, AHB2ENR, APB1ENR, APB2ENR, AHBSMENR, APBSMENR1, APBSMENR2, IOPSMENR; } RCC_TypeDef;
extern RCC_TypeDef fr_rcc_shadow;
#define RCC (&fr_rcc_shadow)
#define RCC_CR_HSION 0x01u
#define RCC_CR_HSIRDY 0x02u
#define RCC_CR_HSEON 0x04u
#define RCC_CR_HSERDY 0x08u
#define RCC_CR_HSEBYP 0x10u
#define RCC_CR_PLLON 0x20u
#define RCC_CR_PLLRDY 0x40u
#define RCC_CFGR_SW 0x07u
#define RCC_CFGR_SWS 0x70u
#define RCC_CFGR_SWS_HSI 0x00u
#define RCC_CFGR_SWS_HSE 0x10u
#define RCC_CFGR_SWS_PLL 0x20u
#define RCC_CFGR_SWS_PLLR 0x20u
#define RCC_BDCR_LSEON 0x0001u
#define RCC_BDCR_LSERDY 0x0002u
#define RCC_BDCR_LSEBYP 0x0004u
#define RCC_BDCR_RTCSEL 0x0300u
#define RCC_BDCR_RTCSEL_0 0x0100u
#define RCC_BDCR_RTCSEL_1 0x0200u
#define RCC_BDCR_RTCEN 0x8000u
#define RCC_CSR_LSION 0x0001u
#define RCC_CSR_LSIRDY 0x0002u

/* ---- state ---- */
typedef struct {
  uint32_t mclk, ulp;                       /* real: CPUCLK (= MCLK) and ULPCLK in Hz; ULPCLK is the bus of the PD0 blocks (UART, I2C, ADC, TIMG0; SPI too except on the G3519 and G5187, see FR_SPI_CLOCK_HZ) */
  uint32_t b_sys, b_hclk, b_pclk1, b_pclk2; /* believed (ST's arithmetic), 0 = not configured yet = same as real */
  uint32_t b_tim1, b_tim2;                  /* believed timer clocks (ST doubles the bus clock when its APB divider is not 1) */
  uint32_t hsi, hse, lsi, lse, msi;         /* oscillator values the program's arithmetic uses */
  uint32_t pll_out;                         /* ST-side PLL output from the last OscConfig, Hz (0 = PLL off) */
  uint8_t  src;                             /* ST-side SYSCLK source now (RCC_SYSCLKSOURCE_*) */
  uint8_t  hsi_on, hse_on, lsi_on, lse_on, pll_on, msi_on;
  uint8_t  policy;                          /* FR_CLK_POLICY */
  uint8_t  systick_div8;                    /* HAL_SYSTICK_CLKSourceConfig(DIV8) */
  uint8_t  hw_fallback;                     /* 1 = the last request could not be made and a lower clock runs */
  uint32_t flash_lat;                       /* last latency the program set (read back by __HAL_FLASH_GET_LATENCY) */
  uint32_t pll_m, pll_n, pll_r, pll_src, pll_mul, pll_prediv;   /* LL_RCC_PLL_ConfigDomain_SYS values, applied at SetSysClkSource */
  uint32_t ahb_div, apb1_div, apb2_div, hsi_div;
  uint32_t mco_hz;                          /* CLK_OUT frequency last set, Hz (for the self-test) */
} fr_clk_t;
extern fr_clk_t fr_clk;

#define FR_CPUCLK_BOOT_HZ_DEFAULT 32000000u
#if !defined(FR_CPUCLK_HZ)
#define FR_CPUCLK_HZ (fr_clk.mclk)             /* CPUCLK in Hz as it runs now: SysTick, delay_cycles, tick */
#endif
#define FR_BUSCLK_HZ (fr_clk.ulp)              /* ULPCLK in Hz as it runs now: the PD0 blocks' baud and divider arithmetic (FR_UARTCLK_HZ and FR_SPI_CLOCK_HZ pick MCLK where a block is in PD1) */
#ifdef __MSPM0G5187__
/* The bus clock of a UNICOMM block follows its power domain: UC0 and UC1 are in PD0 and run from ULPCLK, UC2 and UC3 are in PD1 and run from MCLK
   (MSPM0G5187 data sheet SLVSJB5B, section 8.22.1, Table 8-11; the PD1 blocks sit at 0x40Bx.xxxx). UC0 measured in both clock states
   (logs/mspm0g5187/unicomm-clk-states-2026-12-12/); a UART routed to UC3 is taken from the data sheet, not measured. */
#define FR_UARTCLK_HZ(inst) ((((uintptr_t)(inst)) >> 20) == 0x40Bu ? fr_clk.mclk : fr_clk.ulp)
#else
#define FR_UARTCLK_HZ(inst) FR_BUSCLK_HZ
#endif

/* the clock the program sees, for each kind of read */
uint32_t fr_clk_hclk(void);                    /* HCLK / SystemCoreClock as the program should see it */
uint32_t fr_clk_pclk1(void);
uint32_t fr_clk_pclk2(void);
uint32_t fr_clk_sysclk(void);
void fr_clk_init(void);                        /* read the clock the chip came up with (HAL_Init calls it) */
void fr_clk_set_policy(int policy);            /* 0 keep time, 1 keep register numbers */
void fr_clk_set_osc_values(uint32_t hsi, uint32_t hse);
HAL_StatusTypeDef fr_clk_request(uint32_t st_hclk);   /* make the chip run this many Hz, or the nearest lower; update everything that follows */
uint32_t fr_clk_scale_cpu(uint32_t believed_cycles);   /* cycles at the believed HCLK, as cycles at the real CPUCLK */
uint32_t fr_clk_i2c_tpr(uint32_t clockSpeed, uint32_t timing);     /* the I2C timer period for the bus speed ST's I2C Init asks for (ClockSpeed, or the G0 Timing word) */
void fr_clk_tim_counts(uint32_t num, uint32_t den, uint32_t *pre, uint32_t *per, uint32_t arr);   /* ST's prescaler total and period as the chip's */
extern void *fr_trk_i2c, *fr_trk_spi;      /* the handles last initialised, so a clock change can re-derive their rate */
static inline uint32_t fr_cnt_c(uint32_t st_arr, uint32_t chip_arr, uint32_t v) { return st_arr == chip_arr ? v : (uint32_t)(((uint64_t)v * (chip_arr + 1u)) / ((uint64_t)st_arr + 1u)); }   /* ST count to chip count */
static inline uint32_t fr_cnt_s(uint32_t st_arr, uint32_t chip_arr, uint32_t v) { return st_arr == chip_arr ? v : (uint32_t)(((uint64_t)v * ((uint64_t)st_arr + 1u)) / (chip_arr + 1u)); }   /* chip count to ST count */
uint32_t fr_clk_spi_scr(uint32_t st_prescaler);        /* SPI serial clock divider for the bit rate ST's prescaler asks for */
void fr_clk_tim_scale(const void *tim, uint32_t *num, uint32_t *den);
void fr_clk_tim_scale_for(uint32_t real_timer_hz, uint32_t *num, uint32_t *den);   /* real timer count rate over the believed one (num/den) */
uint32_t fr_clk_adc_range(void);               /* DL_ADC12_CLOCK_FREQ_RANGE_* for the ADC clock the divider gives */
void fr_clk_notify_peripherals(int before);    /* re-derive baud, tick, I2C, SPI and timers (before = 1: quiesce) */
void fr_clk_mco(uint32_t src, uint32_t div);   /* CLK_OUT */
uint32_t fr_clk_mco_hz(void);
uint32_t fr_clk_plan_hz(uint32_t request);     /* the clock the chip would run for a request, Hz */
uint32_t fr_clk_measure_lfclk_hz(void);         /* LFCLK (ST's LSI) counted against SYSOSC; 32768 when the chip has no counter */
uint32_t fr_clk_measure_mclk_hz(void);         /* the self-test's check: count MCLK against LFCLK with the chip's frequency clock counter (0 if the chip has none) */

/* clock gates: ST's __HAL_RCC_<X>_CLK_ENABLE */
enum { FR_GATE_TIM = 1, FR_GATE_UART, FR_GATE_I2C, FR_GATE_SPI, FR_GATE_ADC };
void fr_rcc_gate(int kind, const void *inst, int on);
int fr_rcc_gated(int kind, const void *inst);

/* ST's RCC macros, real here */
#define __HAL_RCC_GET_SYSCLK_SOURCE() ((uint32_t)fr_clk.src)
#define __HAL_RCC_GET_FLAG(f) fr_rcc_flag(f)
uint32_t fr_rcc_flag(uint32_t flag);
#define __HAL_FLASH_GET_LATENCY() (fr_clk.flash_lat)
#define __HAL_RCC_HSI_ENABLE()  fr_rcc_osc(RCC_OSCILLATORTYPE_HSI, 1)
#define __HAL_RCC_HSI_DISABLE() fr_rcc_osc(RCC_OSCILLATORTYPE_HSI, 0)
#define __HAL_RCC_HSE_CONFIG(s) fr_rcc_osc(RCC_OSCILLATORTYPE_HSE, (s) != RCC_HSE_OFF)
#define __HAL_RCC_LSI_ENABLE()  fr_rcc_osc(RCC_OSCILLATORTYPE_LSI, 1)
#define __HAL_RCC_LSI_DISABLE() fr_rcc_osc(RCC_OSCILLATORTYPE_LSI, 0)
#define __HAL_RCC_LSE_CONFIG(s) fr_rcc_osc(RCC_OSCILLATORTYPE_LSE, (s) != RCC_LSE_OFF)
#define __HAL_RCC_PLL_ENABLE()  fr_rcc_osc(0x100u, 1)
#define __HAL_RCC_PLL_DISABLE() fr_rcc_osc(0x100u, 0)
void fr_rcc_osc(uint32_t type, int on);

/* LL: the real calls (the stubs of stm32_ll_names.h are renamed away for these; see stm32_ll_rcc_post.h) */
void fr_ll_set_sysclk(uint32_t src);
uint32_t fr_ll_get_sysclk_status(void);
void fr_ll_pll_config(uint32_t src, uint32_t m, uint32_t n, uint32_t rp);
void fr_ll_pll_config_mul(uint32_t src, uint32_t mul_or_prediv);
void fr_ll_set_prescaler(int which, uint32_t div);   /* 0 AHB, 1 APB1, 2 APB2 */
uint32_t fr_ll_get_prescaler(int which);
void fr_ll_mco(uint32_t src, uint32_t div);

/* LL constants the calls above decode */
#define LL_RCC_PLLSOURCE_HSI RCC_PLLSOURCE_HSI
#define LL_RCC_PLLSOURCE_HSE RCC_PLLSOURCE_HSE
#define LL_RCC_PLLSOURCE_MSI RCC_PLLSOURCE_MSI
#define LL_RCC_PLLSOURCE_HSI_DIV_2 RCC_PLLSOURCE_HSI_DIV2
#define LL_RCC_PLLSOURCE_HSE_DIV_1 RCC_PLLSOURCE_HSE
#define LL_RCC_PLLSOURCE_HSE_DIV_2 5u
#define LL_RCC_MCO1SOURCE_HSI RCC_MCO1SOURCE_HSI
#define LL_RCC_MCO1SOURCE_HSE RCC_MCO1SOURCE_HSE
#define LL_RCC_MCO1SOURCE_PLLCLK RCC_MCO1SOURCE_PLLCLK
#define LL_RCC_MCO1SOURCE_SYSCLK RCC_MCO1SOURCE_SYSCLK
#define LL_RCC_MCO1SOURCE_LSE RCC_MCO1SOURCE_LSE
#define LL_RCC_MCO1SOURCE_LSI RCC_MCO1SOURCE_LSI
#define LL_RCC_MCO1SOURCE_MSI RCC_MCO1SOURCE_MSI
#define LL_RCC_MCO1SOURCE_HSI48 RCC_MCO1SOURCE_HSI48
#define LL_RCC_MCO2SOURCE_SYSCLK RCC_MCO1SOURCE_SYSCLK
#define LL_RCC_MCO2SOURCE_HSE RCC_MCO1SOURCE_HSE
#define LL_RCC_MCO2SOURCE_PLLCLK RCC_MCO1SOURCE_PLLCLK
#include "stm32_ll_rcc_pre.h"

#endif

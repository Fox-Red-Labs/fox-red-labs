/* STM32 LL on MSPM0: the LL calls that do real work (GPIO, SysTick delay, EXTI line set-up, system clock source book-keeping),
 * the instance and type names LL code needs, and the bus clock calls (accepted; ports A and B are powered at HAL_Init).
 * Every other LL_ name is in stm32_ll_names.h (generated): constants with made-up values and calls that do nothing and return 0.
 * Included from stm32_hal_mspm0.h after the HAL part. */
#ifndef STM32_LL_MSPM0_H
#define STM32_LL_MSPM0_H

#ifdef __cplusplus
extern "C" {
#endif

/* peripheral blocks LL code names that the chip has no register-compatible counterpart for: opaque, the calls on them do nothing */
typedef struct { uint32_t unused; uint32_t PMC; } FR_Opaque_TypeDef;   /* PMC: ethernetif.c of the STM32F4 examples writes SYSCFG->PMC; never reached on a board */
#ifdef FR_COMPANION_AM13      /* the companion for the LP-AM13E230 has no RCC shadow */
typedef FR_Opaque_TypeDef RCC_TypeDef;
#define RCC     ((RCC_TypeDef *)0)
#endif
typedef FR_Opaque_TypeDef PWR_TypeDef, FLASH_TypeDef, SYSCFG_TypeDef, IWDG_TypeDef, WWDG_TypeDef, RTC_TypeDef,
                          DMA_TypeDef, DAC_TypeDef, COMP_TypeDef, LPTIM_TypeDef, TAMP_TypeDef, DBGMCU_TypeDef, UCPD_TypeDef, ADC_Common_TypeDef, COMP_Common_TypeDef, OPAMP_TypeDef, LPUART_TypeDef;
#define PWR     ((PWR_TypeDef *)0)
#define FLASH   ((FLASH_TypeDef *)0)
/* ST's EXTI registers by every family's names (F1 and F4: IMR, EMR, RTSR, FTSR, SWIER, PR; G0, G4, L4 and H7: the numbered sets, RPR and FPR, EXTICR). The MSPM0 has no such block: its pin
   interrupts are set by HAL_GPIO_Init with a GPIO_MODE_IT_* mode. A program that writes these registers now compiles, and the write lands in a RAM copy that nothing reads (frl port lists
   it as "compiles but does nothing"). A copy per file, and one no file reads is dropped by the compiler, so the images of programs that never name EXTI->... do not change. */
typedef struct { uint32_t IMR, EMR, RTSR, FTSR, SWIER, PR, IMR1, EMR1, RTSR1, FTSR1, SWIER1, PR1, RPR1, FPR1, IMR2, EMR2, RTSR2, FTSR2, SWIER2, PR2, RPR2, FPR2, IMR3, EMR3, RTSR3, FTSR3, SWIER3, PR3, RPR3, FPR3, EXTICR[4]; } EXTI_TypeDef;
static EXTI_TypeDef fr_exti_regs __attribute__((unused));
#define EXTI    (&fr_exti_regs)
#ifndef RTC
#define RTC     ((RTC_TypeDef *)0)
#endif
#define SYSCFG  ((SYSCFG_TypeDef *)0)
#define WWDG    ((WWDG_TypeDef *)0)
#define DMA1    ((DMA_TypeDef *)1)
#define DMA2    ((DMA_TypeDef *)2)
#define DAC1    ((DAC_TypeDef *)0)
#define DAC     ((DAC_TypeDef *)0)
#define COMP1   ((COMP_TypeDef *)1)
#define COMP2   ((COMP_TypeDef *)2)
#define COMP12_COMMON ((COMP_TypeDef *)0)
#define LPTIM1  ((LPTIM_TypeDef *)1)
#define LPTIM2  ((LPTIM_TypeDef *)2)
#define TAMP    ((TAMP_TypeDef *)0)
#define DBGMCU  ((DBGMCU_TypeDef *)0)
#define ADC1_COMMON ((ADC_Common_TypeDef *)0)
#define ADC12_COMMON ((ADC_Common_TypeDef *)0)
#define ADC123_COMMON ((ADC_Common_TypeDef *)0)

/* ---- GPIO: ST's pin numbers are bit masks; mode, pull, speed and output type are set by separate calls and applied together ---- */
#define LL_GPIO_PIN_0  (1u<<0)
#define LL_GPIO_PIN_1  (1u<<1)
#define LL_GPIO_PIN_2  (1u<<2)
#define LL_GPIO_PIN_3  (1u<<3)
#define LL_GPIO_PIN_4  (1u<<4)
#define LL_GPIO_PIN_5  (1u<<5)
#define LL_GPIO_PIN_6  (1u<<6)
#define LL_GPIO_PIN_7  (1u<<7)
#define LL_GPIO_PIN_8  (1u<<8)
#define LL_GPIO_PIN_9  (1u<<9)
#define LL_GPIO_PIN_10 (1u<<10)
#define LL_GPIO_PIN_11 (1u<<11)
#define LL_GPIO_PIN_12 (1u<<12)
#define LL_GPIO_PIN_13 (1u<<13)
#define LL_GPIO_PIN_14 (1u<<14)
#define LL_GPIO_PIN_15 (1u<<15)
#define LL_GPIO_PIN_ALL 0xFFFFu
#define LL_GPIO_MODE_INPUT     0u
#define LL_GPIO_MODE_OUTPUT    1u
#define LL_GPIO_MODE_ALTERNATE 2u
#define LL_GPIO_MODE_ANALOG    3u
#define LL_GPIO_OUTPUT_PUSHPULL  0u
#define LL_GPIO_OUTPUT_OPENDRAIN 1u
#define LL_GPIO_PULL_NO   0u
#define LL_GPIO_PULL_UP   1u
#define LL_GPIO_PULL_DOWN 2u
#define LL_GPIO_SPEED_FREQ_LOW       0u
#define LL_GPIO_SPEED_FREQ_MEDIUM    1u
#define LL_GPIO_SPEED_FREQ_HIGH      2u
#define LL_GPIO_SPEED_FREQ_VERY_HIGH 3u
#define LL_GPIO_SPEED_LOW       LL_GPIO_SPEED_FREQ_LOW
#define LL_GPIO_SPEED_MEDIUM    LL_GPIO_SPEED_FREQ_MEDIUM
#define LL_GPIO_SPEED_FAST      LL_GPIO_SPEED_FREQ_HIGH
#define LL_GPIO_SPEED_HIGH      LL_GPIO_SPEED_FREQ_VERY_HIGH
typedef struct { uint32_t Pin, Mode, Speed, OutputType, Pull, Alternate; } LL_GPIO_InitTypeDef;
ErrorStatus LL_GPIO_Init(GPIO_TypeDef *port, LL_GPIO_InitTypeDef *init);
ErrorStatus LL_GPIO_DeInit(GPIO_TypeDef *port);
void LL_GPIO_StructInit(LL_GPIO_InitTypeDef *init);
void LL_GPIO_SetPinMode(GPIO_TypeDef *port, uint32_t pin, uint32_t mode);
uint32_t LL_GPIO_GetPinMode(GPIO_TypeDef *port, uint32_t pin);
void LL_GPIO_SetPinPull(GPIO_TypeDef *port, uint32_t pin, uint32_t pull);
uint32_t LL_GPIO_GetPinPull(GPIO_TypeDef *port, uint32_t pin);
void LL_GPIO_SetPinSpeed(GPIO_TypeDef *port, uint32_t pin, uint32_t speed);
void LL_GPIO_SetPinOutputType(GPIO_TypeDef *port, uint32_t pin, uint32_t type);
static inline void LL_GPIO_SetAFPin_0_7(GPIO_TypeDef *p, uint32_t pin, uint32_t af) { (void)p; (void)pin; (void)af; }
static inline void LL_GPIO_SetAFPin_8_15(GPIO_TypeDef *p, uint32_t pin, uint32_t af) { (void)p; (void)pin; (void)af; }

#ifdef FR_COMPANION_AM13    /* TI's layer for the LP-AM13E230 supplies the port calls; these go through them */
static inline void LL_GPIO_SetOutputPin(GPIO_TypeDef *p, uint32_t pin) { HAL_GPIO_WritePin(p, (uint16_t)pin, GPIO_PIN_SET); }
static inline void LL_GPIO_ResetOutputPin(GPIO_TypeDef *p, uint32_t pin) { HAL_GPIO_WritePin(p, (uint16_t)pin, GPIO_PIN_RESET); }
static inline void LL_GPIO_TogglePin(GPIO_TypeDef *p, uint32_t pin) { HAL_GPIO_TogglePin(p, (uint16_t)pin); }
static inline uint32_t LL_GPIO_IsInputPinSet(GPIO_TypeDef *p, uint32_t pin) { return HAL_GPIO_ReadPin(p, (uint16_t)pin) == GPIO_PIN_SET; }
static inline uint32_t LL_GPIO_IsOutputPinSet(GPIO_TypeDef *p, uint32_t pin) { return HAL_GPIO_ReadPin(p, (uint16_t)pin) == GPIO_PIN_SET; }
static inline uint32_t LL_GPIO_ReadInputPort(GPIO_TypeDef *p) { uint32_t v = 0; for (uint32_t i = 0; i < 16; i++) v |= (uint32_t)(HAL_GPIO_ReadPin(p, (uint16_t)(1u << i)) == GPIO_PIN_SET) << i; return v; }
static inline uint32_t LL_GPIO_ReadOutputPort(GPIO_TypeDef *p) { return LL_GPIO_ReadInputPort(p); }
static inline void LL_GPIO_WriteOutputPort(GPIO_TypeDef *p, uint32_t v) { for (uint32_t i = 0; i < 16; i++) HAL_GPIO_WritePin(p, (uint16_t)(1u << i), ((v >> i) & 1u) ? GPIO_PIN_SET : GPIO_PIN_RESET); }
#else
static inline void LL_GPIO_SetOutputPin(GPIO_TypeDef *p, uint32_t pin) { if (p) DL_GPIO_setPins(p, pin); }
static inline void LL_GPIO_ResetOutputPin(GPIO_TypeDef *p, uint32_t pin) { if (p) DL_GPIO_clearPins(p, pin); }
static inline void LL_GPIO_TogglePin(GPIO_TypeDef *p, uint32_t pin) { if (p) DL_GPIO_togglePins(p, pin); }
static inline uint32_t LL_GPIO_IsInputPinSet(GPIO_TypeDef *p, uint32_t pin) { return p && DL_GPIO_readPins(p, pin) == pin; }
static inline uint32_t LL_GPIO_IsOutputPinSet(GPIO_TypeDef *p, uint32_t pin) { return p && (DL_GPIO_readPins(p, pin) == pin); }
static inline uint32_t LL_GPIO_ReadInputPort(GPIO_TypeDef *p) { return p ? DL_GPIO_readPins(p, 0xFFFFu) : 0u; }
static inline uint32_t LL_GPIO_ReadOutputPort(GPIO_TypeDef *p) { return p ? DL_GPIO_readPins(p, 0xFFFFu) : 0u; }
static inline void LL_GPIO_WriteOutputPort(GPIO_TypeDef *p, uint32_t v) { if (p) { DL_GPIO_clearPins(p, 0xFFFFu & ~v); DL_GPIO_setPins(p, v & 0xFFFFu); } }
#endif

/* ---- clocks and time ---- */
#define LL_RCC_SYS_CLKSOURCE_HSI        0u
#define LL_RCC_SYS_CLKSOURCE_HSISYS     0u
#define LL_RCC_SYS_CLKSOURCE_HSE        1u
#define LL_RCC_SYS_CLKSOURCE_PLL        2u
#define LL_RCC_SYS_CLKSOURCE_PLLRCLK    2u
#define LL_RCC_SYS_CLKSOURCE_LSI        3u
#define LL_RCC_SYS_CLKSOURCE_LSE        4u
#define LL_RCC_SYS_CLKSOURCE_STATUS_HSI     (0u << 2)
#define LL_RCC_SYS_CLKSOURCE_STATUS_HSISYS  (0u << 2)
#define LL_RCC_SYS_CLKSOURCE_STATUS_HSE     (1u << 2)
#define LL_RCC_SYS_CLKSOURCE_STATUS_PLL     (2u << 2)
#define LL_RCC_SYS_CLKSOURCE_STATUS_PLLRCLK (2u << 2)
#define LL_RCC_SYS_CLKSOURCE_STATUS_LSI     (3u << 2)
#define LL_RCC_SYS_CLKSOURCE_STATUS_LSE     (4u << 2)
void LL_RCC_SetSysClkSource(uint32_t src);
uint32_t LL_RCC_GetSysClkSource(void);
typedef struct { uint32_t SYSCLK_Frequency, HCLK_Frequency, PCLK1_Frequency, PCLK2_Frequency; } LL_RCC_ClocksTypeDef;
void LL_RCC_GetSystemClocksFreq(LL_RCC_ClocksTypeDef *c);
void LL_SetSystemCoreClock(uint32_t hz);
void LL_Init1msTick(uint32_t hclk);
void LL_InitTick(uint32_t hclk, uint32_t ticks);
void LL_mDelay(uint32_t ms);
#define LL_SYSTICK_CLKSOURCE_HCLK_DIV8 0u
#define LL_SYSTICK_CLKSOURCE_HCLK      4u
static inline uint32_t LL_SYSTICK_IsActiveCounterFlag(void) { return (SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == (SysTick_CTRL_COUNTFLAG_Msk); }
static inline void LL_SYSTICK_SetClkSource(uint32_t s) { (void)s; }
static inline void LL_SYSTICK_EnableIT(void) { SysTick->CTRL |= SysTick_CTRL_TICKINT_Msk; }
static inline void LL_SYSTICK_DisableIT(void) { SysTick->CTRL &= ~SysTick_CTRL_TICKINT_Msk; }
static inline uint32_t LL_SYSTICK_IsEnabledIT(void) { return (SysTick->CTRL & SysTick_CTRL_TICKINT_Msk) != 0; }
#define LL_UTILS_HSEBYPASS_ON 1u
#define LL_UTILS_HSEBYPASS_OFF 0u
typedef struct { uint32_t PLLM, PLLN, PLLP, PLLR, PLLQ; } LL_UTILS_PLLInitTypeDef;
typedef struct { uint32_t AHBCLKDivider, APB1CLKDivider, APB2CLKDivider; } LL_UTILS_ClkInitTypeDef;
ErrorStatus LL_PLL_ConfigSystemClock_HSI(LL_UTILS_PLLInitTypeDef *p, LL_UTILS_ClkInitTypeDef *c);
ErrorStatus LL_PLL_ConfigSystemClock_HSE(uint32_t hse, uint32_t bypass, LL_UTILS_PLLInitTypeDef *p, LL_UTILS_ClkInitTypeDef *c);

/* bus clocks: ports A and B are powered at HAL_Init; the rest has no clock gate to open */
#ifdef FR_COMPANION_AM13
static inline void LL_IOP_GRP1_EnableClock(uint32_t p) { (void)p; }
static inline void LL_AHB1_GRP1_EnableClock(uint32_t p) { (void)p; }
static inline void LL_AHB2_GRP1_EnableClock(uint32_t p) { (void)p; }
#else
static inline void LL_IOP_GRP1_EnableClock(uint32_t p) { (void)p; DL_GPIO_enablePower(GPIOA); DL_GPIO_enablePower(GPIOB); delay_cycles(FR_PWREN_CYCLES); }
static inline void LL_AHB1_GRP1_EnableClock(uint32_t p) { (void)p; DL_GPIO_enablePower(GPIOA); DL_GPIO_enablePower(GPIOB); delay_cycles(FR_PWREN_CYCLES); }
static inline void LL_AHB2_GRP1_EnableClock(uint32_t p) { (void)p; DL_GPIO_enablePower(GPIOA); DL_GPIO_enablePower(GPIOB); delay_cycles(FR_PWREN_CYCLES); }
#endif
static inline void LL_APB1_GRP1_EnableClock(uint32_t p) { (void)p; }
static inline void LL_APB1_GRP2_EnableClock(uint32_t p) { (void)p; }
static inline void LL_APB2_GRP1_EnableClock(uint32_t p) { (void)p; }
static inline void LL_IOP_GRP1_DisableClock(uint32_t p) { (void)p; }
static inline void LL_AHB1_GRP1_DisableClock(uint32_t p) { (void)p; }
static inline void LL_APB1_GRP1_DisableClock(uint32_t p) { (void)p; }
static inline void LL_APB2_GRP1_DisableClock(uint32_t p) { (void)p; }
static inline uint32_t LL_IOP_GRP1_IsEnabledClock(uint32_t p) { (void)p; return 1; }
static inline uint32_t LL_AHB1_GRP1_IsEnabledClock(uint32_t p) { (void)p; return 1; }
static inline uint32_t LL_APB1_GRP1_IsEnabledClock(uint32_t p) { (void)p; return 1; }
static inline uint32_t LL_APB2_GRP1_IsEnabledClock(uint32_t p) { (void)p; return 1; }
static inline void LL_FLASH_SetLatency(uint32_t l) { (void)l; }
static inline uint32_t LL_FLASH_GetLatency(void) { return 0; }

/* ---- EXTI: a line is a pin number; the port comes from the SetEXTISource call, A by default ---- */
#define LL_EXTI_LINE_0  (1u<<0)
#define LL_EXTI_LINE_1  (1u<<1)
#define LL_EXTI_LINE_2  (1u<<2)
#define LL_EXTI_LINE_3  (1u<<3)
#define LL_EXTI_LINE_4  (1u<<4)
#define LL_EXTI_LINE_5  (1u<<5)
#define LL_EXTI_LINE_6  (1u<<6)
#define LL_EXTI_LINE_7  (1u<<7)
#define LL_EXTI_LINE_8  (1u<<8)
#define LL_EXTI_LINE_9  (1u<<9)
#define LL_EXTI_LINE_10 (1u<<10)
#define LL_EXTI_LINE_11 (1u<<11)
#define LL_EXTI_LINE_12 (1u<<12)
#define LL_EXTI_LINE_13 (1u<<13)
#define LL_EXTI_LINE_14 (1u<<14)
#define LL_EXTI_LINE_15 (1u<<15)
#define LL_EXTI_LINE_ALL_0_31 0xFFFFFFFFu
#define LL_EXTI_MODE_IT 1u
#define LL_EXTI_MODE_EVENT 2u
#define LL_EXTI_MODE_IT_EVENT 3u
#define LL_EXTI_TRIGGER_NONE 0u
#define LL_EXTI_TRIGGER_RISING 1u
#define LL_EXTI_TRIGGER_FALLING 2u
#define LL_EXTI_TRIGGER_RISING_FALLING 3u
typedef struct { uint32_t Line_0_31, Line_32_63, Line_64_95; FunctionalState LineCommand; uint8_t Mode, Trigger; } LL_EXTI_InitTypeDef;
ErrorStatus LL_EXTI_Init(LL_EXTI_InitTypeDef *init);
ErrorStatus LL_EXTI_DeInit(void);
void LL_EXTI_StructInit(LL_EXTI_InitTypeDef *init);
void LL_EXTI_SetEXTISource(uint32_t port, uint32_t line);
static inline void LL_SYSCFG_SetEXTISource(uint32_t port, uint32_t line) { LL_EXTI_SetEXTISource(port, line); }

/* ---- the user LED and button of ST's Nucleo boards (ST's BSP), on the LaunchPad kit's own LED and a free pin ---- */
typedef enum { LED1 = 0, LED2 = 1, LED3 = 2, LED4 = 3, LED5 = 4, LED_GREEN = 3, LED_RED = 2, LED_BLUE = 4 } Led_TypeDef;
typedef enum { BUTTON_USER = 0, BUTTON_KEY = 0, BUTTON_TAMPER = 0, BUTTON_WAKEUP = 0 } Button_TypeDef;
typedef enum { BUTTON_MODE_GPIO = 0, BUTTON_MODE_EXTI = 1 } ButtonMode_TypeDef;
typedef enum { JOY_NONE = 0 } JOYState_TypeDef;
#define LEDn 4
#define BUTTONn 1
#define USER_BUTTON_PIN        GPIO_PIN_13
#define USER_BUTTON_GPIO_PORT  GPIOB
#ifdef FR_COMPANION_AM13
#define USER_BUTTON_EXTI_IRQn  FR_IRQ_NONE
#define KEY_BUTTON_EXTI_IRQn   FR_IRQ_NONE
#else
#ifdef __MSPM33C321A__
#define USER_BUTTON_EXTI_IRQn  GPIOB_INT_IRQn
#else
#define USER_BUTTON_EXTI_IRQn  GPIOA_INT_IRQn
#endif
#endif
#define KEY_BUTTON_PIN         GPIO_PIN_13
#define KEY_BUTTON_GPIO_PORT   GPIOB
#ifndef FR_COMPANION_AM13
#ifdef __MSPM33C321A__
#define KEY_BUTTON_EXTI_IRQn   GPIOB_INT_IRQn
#else
#define KEY_BUTTON_EXTI_IRQn   GPIOA_INT_IRQn
#endif
#endif
#ifdef FR_COMPANION_AM13
#define LED2_PIN               GPIO_PIN_5   /* the LP-AM13E230's LED4 */
#define LED2_GPIO_PORT         GPIOA
#define LED4_PIN               GPIO_PIN_5
#define LED4_GPIO_PORT         GPIOA
#elif defined(__MSPM33C321A__)
#define LED2_PIN               GPIO_PIN_27  /* the LaunchPad kit's green LED, PC27 */
#define LED2_GPIO_PORT         GPIOC
#define LED4_PIN               GPIO_PIN_27
#define LED4_GPIO_PORT         GPIOC
#define LED1_PIN               GPIO_PIN_27
#define LED1_GPIO_PORT         GPIOC
#define LED3_PIN               GPIO_PIN_27
#define LED3_GPIO_PORT         GPIOC
#define LED1_GPIO_CLK_ENABLE() ((void)0)
#define LED2_GPIO_CLK_ENABLE() ((void)0)
#define LED3_GPIO_CLK_ENABLE() ((void)0)
#define LED4_GPIO_CLK_ENABLE() ((void)0)
#define LED1_GPIO_CLK_DISABLE() ((void)0)
#define LED2_GPIO_CLK_DISABLE() ((void)0)
#define LED3_GPIO_CLK_DISABLE() ((void)0)
#define LED4_GPIO_CLK_DISABLE() ((void)0)
#elif defined(FR_BOARD_C1104)
#define LED2_PIN               GPIO_PIN_22  /* LED1 on the LP-MSPM0C1104 */
#define LED2_GPIO_PORT         GPIOA
#define LED4_PIN               GPIO_PIN_22
#define LED4_GPIO_PORT         GPIOA
#else
#define LED2_PIN               GPIO_PIN_0
#define LED2_GPIO_PORT         GPIOA
#define LED4_PIN               GPIO_PIN_0
#define LED4_GPIO_PORT         GPIOA
#endif
#ifndef LED4_GPIO_CLK_ENABLE            /* ST's examples call these directly (GPIO_IOToggle); the port is powered by HAL_Init */
#define LED1_GPIO_CLK_ENABLE() ((void)0)
#define LED2_GPIO_CLK_ENABLE() ((void)0)
#define LED3_GPIO_CLK_ENABLE() ((void)0)
#define LED4_GPIO_CLK_ENABLE() ((void)0)
#define LED1_GPIO_CLK_DISABLE() ((void)0)
#define LED2_GPIO_CLK_DISABLE() ((void)0)
#define LED3_GPIO_CLK_DISABLE() ((void)0)
#define LED4_GPIO_CLK_DISABLE() ((void)0)
#endif
#if defined(FR_ST_PINMAP) && defined(__has_include)   /* frl port: a BSP_LED_* function the project defines itself (FR_OWN_BSP_LED_<name>) is left out here, so its own prototype and body win */
#if __has_include("fr_project_names.h")
#include "fr_project_names.h"
#endif
#endif
#ifndef FR_OWN_BSP_LED_Init
void BSP_LED_Init(Led_TypeDef led);
#endif
#ifndef FR_OWN_BSP_LED_DeInit
void BSP_LED_DeInit(Led_TypeDef led);
#endif
#ifndef FR_OWN_BSP_LED_On
void BSP_LED_On(Led_TypeDef led);
#endif
#ifndef FR_OWN_BSP_LED_Off
void BSP_LED_Off(Led_TypeDef led);
#endif
#ifndef FR_OWN_BSP_LED_Toggle
void BSP_LED_Toggle(Led_TypeDef led);
#endif
void BSP_PB_Init(Button_TypeDef b, ButtonMode_TypeDef m);
void BSP_PB_DeInit(Button_TypeDef b);
uint32_t BSP_PB_GetState(Button_TypeDef b);
void BSP_PB_IRQHandler(Button_TypeDef b);
void BSP_PB_Callback(Button_TypeDef b);

/* ---- LP-MSPM0G5187: the LL ADC calls ST's Examples_LL/ADC examples use, as real functions (bodies in stm32_hal_adc_g5187.inc, on the same code as the HAL ADC).
   The generated stubs of the same names in stm32_ll_names.h are renamed out of the way (stm32_ll_adc_rename.h and stm32_ll_adc_unrename.h, made from the list below).
   The init structures are passed as void * here because their types are declared further down; ST's calls pass the right pointers. ---- */
#if defined(__MSPM0G5187__) && !defined(__MSPM33C321A__)
#define LL_ADC_RESOLUTION_12B 12u            /* the value is the number of bits, as ADC_RESOLUTION_12B */
#define LL_ADC_RESOLUTION_10B 10u
#define LL_ADC_RESOLUTION_8B 8u
#define LL_ADC_RESOLUTION_6B 6u
#define LL_ADC_CHANNEL_0 0u
#define LL_ADC_CHANNEL_1 1u
#define LL_ADC_CHANNEL_2 2u
#define LL_ADC_CHANNEL_3 3u
#define LL_ADC_CHANNEL_4 4u
#define LL_ADC_CHANNEL_5 5u
#define LL_ADC_CHANNEL_6 6u
#define LL_ADC_CHANNEL_7 7u
#define LL_ADC_CHANNEL_8 8u
#define LL_ADC_CHANNEL_9 9u
#define LL_ADC_CHANNEL_10 10u
#define LL_ADC_CHANNEL_11 11u
#define LL_ADC_CHANNEL_TEMPSENSOR ADC_CHANNEL_TEMPSENSOR            /* the channel numbers are ADC_CHANNEL_n's: the table in stm32_hal_adc_g5187.inc */
#define LL_ADC_CHANNEL_VREFINT ADC_CHANNEL_VREFINT                  /* no such input on the chip: the rank call leaves the channel unconfigured */
#define LL_ADC_REG_RANK_1 1u
#define LL_ADC_REG_RANK_2 2u
#define LL_ADC_REG_RANK_3 3u
#define LL_ADC_REG_RANK_4 4u
#define LL_ADC_REG_RANK_5 5u
#define LL_ADC_REG_RANK_6 6u
#define LL_ADC_REG_RANK_7 7u
#define LL_ADC_REG_RANK_8 8u
#define LL_ADC_REG_TRIG_SOFTWARE 0u
#define LL_ADC_REG_TRIG_EXT_TIM2_TRGO 2u
#define LL_ADC_REG_TRIG_EXT_RISING 1u
#define LL_ADC_REG_TRIG_EXT_FALLING 2u
#define LL_ADC_REG_TRIG_EXT_RISINGFALLING 3u
#define LL_ADC_REG_CONV_SINGLE 0u
#define LL_ADC_REG_CONV_CONTINUOUS 1u
#define LL_ADC_REG_DMA_TRANSFER_NONE 0u
#define LL_ADC_REG_DMA_TRANSFER_LIMITED 1u
#define LL_ADC_REG_DMA_TRANSFER_UNLIMITED 2u
#define LL_ADC_DMA_REG_REGULAR_DATA 0u
#define LL_ADC_DELAY_INTERNAL_REGUL_STAB_US 20u     /* ST's value; the chip has no regulator to wait for */
#define LL_ADC_DELAY_CALIB_ENABLE_ADC_CYCLES 2u
#define __LL_ADC_DIGITAL_SCALE(res) ((1u << (res)) - 1u)
#define __LL_ADC_CALC_DATA_TO_VOLTAGE(vdda_mv, data, res) ((uint32_t)(data) * (uint32_t)(vdda_mv) / __LL_ADC_DIGITAL_SCALE(res))
ErrorStatus LL_ADC_Init(void *ADCx, void *init);
ErrorStatus LL_ADC_REG_Init(void *ADCx, void *init);
void LL_ADC_REG_SetSequencerConfigurable(void *ADCx, uint32_t cfg);
uint32_t LL_ADC_IsActiveFlag_CCRDY(const void *ADCx);
void LL_ADC_ClearFlag_CCRDY(void *ADCx);
void LL_ADC_SetOverSamplingScope(void *ADCx, uint32_t scope);
void LL_ADC_SetTriggerFrequencyMode(void *ADCx, uint32_t mode);
void LL_ADC_SetSamplingTimeCommonChannels(void *ADCx, uint32_t which, uint32_t time);
void LL_ADC_DisableIT_EOC(void *ADCx);
void LL_ADC_DisableIT_EOS(void *ADCx);
void LL_ADC_DisableIT_OVR(void *ADCx);
void LL_ADC_EnableIT_OVR(void *ADCx);
void LL_ADC_EnableIT_EOC(void *ADCx);
void LL_ADC_EnableInternalRegulator(void *ADCx);
void LL_ADC_REG_SetSequencerRanks(void *ADCx, uint32_t rank, uint32_t channel);
void LL_ADC_SetChannelSamplingTime(void *ADCx, uint32_t channel, uint32_t time);
uint32_t LL_ADC_REG_GetDMATransfer(const void *ADCx);
void LL_ADC_REG_SetDMATransfer(void *ADCx, uint32_t mode);
void LL_ADC_REG_SetTriggerEdge(void *ADCx, uint32_t edge);
void LL_ADC_StartCalibration(void *ADCx);
uint32_t LL_ADC_IsCalibrationOnGoing(const void *ADCx);
void LL_ADC_Enable(void *ADCx);
uint32_t LL_ADC_IsEnabled(const void *ADCx);
uint32_t LL_ADC_IsActiveFlag_ADRDY(const void *ADCx);
void LL_ADC_ClearFlag_ADRDY(void *ADCx);
uint32_t LL_ADC_IsDisableOngoing(const void *ADCx);
uint32_t LL_ADC_REG_IsConversionOngoing(const void *ADCx);
void LL_ADC_REG_StartConversion(void *ADCx);
uint32_t LL_ADC_IsActiveFlag_EOC(const void *ADCx);
void LL_ADC_ClearFlag_EOC(void *ADCx);
uint16_t LL_ADC_REG_ReadConversionData12(const void *ADCx);
uint32_t LL_ADC_DMA_GetRegAddr(const void *ADCx, uint32_t reg);
#endif /* __MSPM0G5187__ and not the MSPM33 */

#ifdef __cplusplus
}
#endif
#endif

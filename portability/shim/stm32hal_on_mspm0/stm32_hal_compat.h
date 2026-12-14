/* STM32 HAL on MSPM0: the part of ST's API that does not depend on which MSPM0 it is.
 * Included at the end of stm32_hal_mspm0.h. Types, constants and calls here either do real work on any MSPM0 (tick, delay, flash
 * calls that DriverLib has everywhere) or are accepted and listed as "no effect" in docs/porting/stm32-hal.md (clock tree,
 * regulator scaling, alternate-function numbers, clock-enable macros): the clock is set in one place, SysConfig. */
#ifndef STM32_HAL_COMPAT_H
#define STM32_HAL_COMPAT_H

#include <stddef.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- libc names the STM32 toolchain has and TI's C library does not (bodies: stm32_hal_extra.c, weak, so a project's own definition wins) ---- */
#ifndef strnlen   /* with __STDC_WANT_LIB_EXT1__ TI's <string.h> maps strnlen to its own strnlen_s */
size_t strnlen(const char *s, size_t n);
#endif
int strcasecmp(const char *a, const char *b);                 /* in TI's libc.a, but declared only in <strings.h>, whose inline index() does not compile as C++ */
int strncasecmp(const char *a, const char *b, size_t n);
size_t strlcpy(char *dst, const char *src, size_t size);
char *strtok_r(char *s, const char *delim, char **save);

/* ---- ST's basic types (FlagStatus, FunctionalState, ErrorStatus) are in stm32_hal_mspm0.h ---- */
#define IS_FUNCTIONAL_STATE(S) (((S) == DISABLE) || ((S) == ENABLE))
#define READ_BIT(REG, BIT)  ((REG) & (BIT))
#define CLEAR_BIT(REG, BIT) ((REG) &= ~(BIT))
#define SET_BIT(REG, BIT)   ((REG) |= (BIT))
#define WRITE_REG(REG, VAL) ((REG) = (VAL))
#define READ_REG(REG)       ((REG))
#if defined(FR_SPI_CR1) && !defined(__cplusplus)
/* An SPI instance's CR1 (type fr_spi_cr1_t) goes to fr_spi_cr1_modify; every other register is read, masked and written as ST's macro does. */
extern uint32_t fr_reg_unused;
#define FR_REG_PTR(REG) _Generic((REG), fr_spi_cr1_t: &fr_reg_unused, default: &(REG))
#define MODIFY_REG(REG, CLEARMASK, SETMASK) (_Generic((REG), fr_spi_cr1_t: 1, default: 0) \
  ? fr_spi_cr1_modify((const void *)&(REG), (uint32_t)(CLEARMASK), (uint32_t)(SETMASK)) \
  : (void)(*FR_REG_PTR(REG) = ((*FR_REG_PTR(REG)) & (~(CLEARMASK))) | (SETMASK)))
#else
#define MODIFY_REG(REG, CLEARMASK, SETMASK) WRITE_REG((REG), (((READ_REG(REG)) & (~(CLEARMASK))) | (SETMASK)))
#endif
#define CLEAR_REG(REG)      ((REG) = 0x0)
#define POSITION_VAL(VAL)   (__builtin_ctz(VAL))
#define __STATIC_INLINE_UNUSED static inline
#define __RAM_FUNC
#define __NOINLINE __attribute__((noinline))
#define HAL_IS_BIT_SET(REG, BIT) (((REG) & (BIT)) != 0U)
#define HAL_IS_BIT_CLR(REG, BIT) (((REG) & (BIT)) == 0U)
#define __HAL_LINKDMA(__HANDLE__, __PPP_DMA_FIELD__, __DMA_HANDLE__) \
  do { (__HANDLE__)->__PPP_DMA_FIELD__ = &(__DMA_HANDLE__); (__DMA_HANDLE__).Parent = (__HANDLE__); } while (0)
#define HAL_VERSION_MAJOR 1u
uint32_t HAL_GetHalVersion(void);
uint32_t HAL_GetREVID(void);
uint32_t HAL_GetDEVID(void);
uint32_t HAL_GetUIDw0(void);
uint32_t HAL_GetUIDw1(void);
uint32_t HAL_GetUIDw2(void);

/* ---- what ST's stm32xxxx_hal_conf.h defines for the HAL (the project's copy is not read): defaults here, a -D on the command line wins ---- */
#ifndef TICK_INT_PRIORITY
#define TICK_INT_PRIORITY 0u
#endif
#ifndef HSE_VALUE
#define HSE_VALUE 8000000u
#endif
#ifndef HSI_VALUE
#define HSI_VALUE 16000000u
#endif
#ifndef LSI_VALUE
#define LSI_VALUE 32000u
#endif
#ifndef LSE_VALUE
#define LSE_VALUE 32768u
#endif
#ifndef HSE_STARTUP_TIMEOUT
#define HSE_STARTUP_TIMEOUT 100u
#endif
#ifndef VDD_VALUE
#define VDD_VALUE 3300u
#endif
#ifndef PREFETCH_ENABLE
#define PREFETCH_ENABLE 1u
#endif
#ifndef INSTRUCTION_CACHE_ENABLE
#define INSTRUCTION_CACHE_ENABLE 1u
#endif
#ifndef DATA_CACHE_ENABLE
#define DATA_CACHE_ENABLE 1u
#endif
#ifndef USE_RTOS
#define USE_RTOS 0u
#endif
#ifndef assert_param
#define assert_param(expr) ((void)0U)
#endif

/* ---- tick ---- */
#ifndef HAL_TICK_FREQ_10HZ   /* TI's layer for the LP-AM13E230 defines these as macros */
typedef enum { HAL_TICK_FREQ_10HZ = 100U, HAL_TICK_FREQ_100HZ = 10U, HAL_TICK_FREQ_1KHZ = 1U, HAL_TICK_FREQ_DEFAULT = HAL_TICK_FREQ_1KHZ } HAL_TickFreqTypeDef;
#endif
extern volatile uint32_t uwTick;
extern uint32_t uwTickPrio, uwTickFreq;
extern uint32_t SystemCoreClock;
void SystemInit(void);
void SystemCoreClockUpdate(void);
uint32_t HAL_GetTickPrio(void);
uint32_t HAL_GetTickFreq(void);
HAL_StatusTypeDef HAL_SetTickFreq(uint32_t freq);
HAL_StatusTypeDef HAL_InitTick(uint32_t tickPriority);
HAL_StatusTypeDef HAL_DeInit(void);
void HAL_SuspendTick(void);
void HAL_ResumeTick(void);
void HAL_MspInit(void);
void HAL_MspDeInit(void);
uint32_t HAL_SYSTICK_Config(uint32_t ticks);
void HAL_SYSTICK_CLKSourceConfig(uint32_t src);
void HAL_SYSTICK_IRQHandler(void);
void HAL_SYSTICK_Callback(void);
#define SYSTICK_CLKSOURCE_HCLK_DIV8 0u
#define SYSTICK_CLKSOURCE_HCLK      4u
#ifndef __MSPM33C321A__
#define HAL_NVIC_GetPriority(irq, grp, p, s) do { *(p) = NVIC_GetPriority(irq); *(s) = 0; (void)(grp); } while (0)
#endif
#ifndef __MSPM33C321A__   /* the Cortex-M33 has real priority grouping and priority decoding: stm32_hal_mspm33.inc */
#define HAL_NVIC_SetPriorityGrouping(g) ((void)(g))
#define HAL_NVIC_GetPriorityGrouping() 0u
#endif
#define HAL_NVIC_SetPendingIRQ(i)  NVIC_SetPendingIRQ(i)
#define HAL_NVIC_GetPendingIRQ(i)  NVIC_GetPendingIRQ(i)
#define HAL_NVIC_ClearPendingIRQ(i) NVIC_ClearPendingIRQ(i)
#define HAL_NVIC_GetActive(i) 0u
#ifdef __MSPM33C321A__   /* ST's values are the AIRCR PRIGROUP field itself, which the M33 honors (6 priority bits here: 0x3 gives 16 pre-empt levels and 4 sub-levels, 0x4 gives 8 and 8) */
#define NVIC_PRIORITYGROUP_0 7u
#define NVIC_PRIORITYGROUP_1 6u
#define NVIC_PRIORITYGROUP_2 5u
#define NVIC_PRIORITYGROUP_3 4u
#define NVIC_PRIORITYGROUP_4 3u
#else
#define NVIC_PRIORITYGROUP_0 0u
#define NVIC_PRIORITYGROUP_1 1u
#define NVIC_PRIORITYGROUP_2 2u
#define NVIC_PRIORITYGROUP_3 3u
#define NVIC_PRIORITYGROUP_4 4u
#endif

/* ---- RCC and PWR: the clock tree is SysConfig's; these accept ST's set-up code and report what the chip runs at ---- */
HAL_StatusTypeDef HAL_RCC_OscConfig(RCC_OscInitTypeDef *o);
HAL_StatusTypeDef HAL_RCC_ClockConfig(RCC_ClkInitTypeDef *c, uint32_t flashLatency);
HAL_StatusTypeDef HAL_RCCEx_PeriphCLKConfig(RCC_PeriphCLKInitTypeDef *p);
void HAL_RCC_GetOscConfig(RCC_OscInitTypeDef *o);
void HAL_RCC_GetClockConfig(RCC_ClkInitTypeDef *c, uint32_t *latency);
HAL_StatusTypeDef HAL_RCC_DeInit(void);
void HAL_RCC_EnableCSS(void);
void HAL_RCC_DisableCSS(void);
void HAL_RCC_MCOConfig(uint32_t mco, uint32_t src, uint32_t div);
uint32_t HAL_RCC_GetSysClockFreq(void);
uint32_t HAL_RCC_GetHCLKFreq(void);
uint32_t HAL_RCC_GetPCLK1Freq(void);
uint32_t HAL_RCC_GetPCLK2Freq(void);
uint32_t HAL_RCCEx_GetPeriphCLKFreq(uint32_t periph);
#define HAL_PWR_EnableBkUpAccess()  ((void)0)
#define HAL_PWR_DisableBkUpAccess() ((void)0)
HAL_StatusTypeDef HAL_PWREx_ControlVoltageScaling(uint32_t scale);
void HAL_PWR_EnterSLEEPMode(uint32_t regulator, uint8_t entry);
void HAL_PWR_EnterSTOPMode(uint32_t regulator, uint8_t entry);
void HAL_PWR_EnterSTANDBYMode(void);
#define HAL_PWR_EnableSleepOnExit()  SCB->SCR |= SCB_SCR_SLEEPONEXIT_Msk
#define HAL_PWR_DisableSleepOnExit() SCB->SCR &= ~SCB_SCR_SLEEPONEXIT_Msk
#define HAL_PWR_EnableSEVOnPend()    ((void)0)
#define HAL_PWR_DisableSEVOnPend()   ((void)0)
#ifdef __MSPM0L2228__
#define HAL_PWR_EnableWakeUpPin(p)   fr_pwr_wakepin((p), 1)
#define HAL_PWR_DisableWakeUpPin(p)  fr_pwr_wakepin((p), 0)
#else
#define HAL_PWR_EnableWakeUpPin(p)   ((void)(p))
#define HAL_PWR_DisableWakeUpPin(p)  ((void)(p))
#endif
#define HAL_PWR_PVDConfig(c)         ((void)(c))
#define HAL_PWR_EnablePVD()          ((void)0)
#define HAL_PWR_DisablePVD()         ((void)0)
#define HAL_PWR_PVD_IRQHandler()     ((void)0)
#define HAL_PWREx_EnableLowPowerRunMode()  ((void)0)
#define HAL_PWREx_DisableLowPowerRunMode() ((void)0)
#define HAL_PWREx_DisableUCPDDeadBattery() ((void)0)
#define HAL_PWREx_EnableBkUpReg() HAL_OK
#define HAL_PWREx_DisableBkUpReg() HAL_OK
#define HAL_PWREx_EnableFlashPowerDown(...) ((void)0)   /* G0 passes a mode, F4 none */
#define HAL_PWREx_DisableFlashPowerDown(m) ((void)(m))
#define __HAL_RCC_COMP_CLK_ENABLE() ((void)0)
#define HAL_PWREx_EnableUCPDStrobe()  ((void)0)
#define HAL_PWREx_DisableUCPDStrobe() ((void)0)
#define HAL_PWREx_EnableGPIOPullUp(p, m)   ((void)(p), (void)(m), HAL_OK)
#define HAL_PWREx_EnableGPIOPullDown(p, m) ((void)(p), (void)(m), HAL_OK)
#define HAL_PWREx_EnablePullUpPullDownConfig()  ((void)0)
#define HAL_PWREx_DisablePullUpPullDownConfig() ((void)0)
#ifdef __MSPM0L2228__
#include "stm32_hal_lcd_l2228.h"
uint32_t fr_pwr_get_flag(uint32_t f);
void fr_pwr_clear_flag(uint32_t f);
void fr_pwr_wakepin(uint32_t pin, int on);
uint32_t fr_pwr_reset_cause(void);
void fr_rtc_force_event(int n);
uint32_t fr_rtc_flag(uint32_t f);
void fr_rtc_clear_flag(uint32_t f);
#define __HAL_RTC_GET_FLAG(h, f) fr_rtc_flag(f)
#define __HAL_RTC_CLEAR_FLAG(h, f) fr_rtc_clear_flag(f)
#define __HAL_RTC_ALARM_GET_FLAG(h, f) fr_rtc_flag(f)
#define __HAL_RTC_ALARM_CLEAR_FLAG(h, f) fr_rtc_clear_flag(f)
#define __HAL_RTC_WAKEUPTIMER_GET_FLAG(h, f) fr_rtc_flag(f)
#define __HAL_RTC_WAKEUPTIMER_CLEAR_FLAG(h, f) fr_rtc_clear_flag(f)
#define __HAL_RTC_TIMESTAMP_GET_FLAG(h, f) fr_rtc_flag(f)
#define __HAL_RTC_TIMESTAMP_CLEAR_FLAG(h, f) fr_rtc_clear_flag(f)
#define __HAL_RTC_TAMPER_GET_FLAG(h, f) fr_rtc_flag(f)
#define __HAL_RTC_TAMPER_CLEAR_FLAG(h, f) fr_rtc_clear_flag(f)
#define __HAL_PWR_GET_FLAG(f) fr_pwr_get_flag(f)
#define __HAL_PWR_CLEAR_FLAG(f) fr_pwr_clear_flag(f)
HAL_StatusTypeDef HAL_PWREx_EnterSTOP0Mode(uint8_t entry);
HAL_StatusTypeDef HAL_PWREx_EnterSTOP1Mode(uint8_t entry);
#else
#define __HAL_PWR_GET_FLAG(f) 0u
#define __HAL_PWR_CLEAR_FLAG(f) ((void)(f))
#endif
#define __HAL_PWR_VOLTAGESCALING_CONFIG(s) ((void)(s))
#define __HAL_FLASH_SET_LATENCY(l) ((void)(l))
#define __HAL_FLASH_PREFETCH_BUFFER_ENABLE()  ((void)0)
#define __HAL_FLASH_PREFETCH_BUFFER_DISABLE() ((void)0)
#define __HAL_FLASH_INSTRUCTION_CACHE_ENABLE()  ((void)0)
#define __HAL_FLASH_DATA_CACHE_ENABLE()         ((void)0)
#define __HAL_FLASH_INSTRUCTION_CACHE_RESET()   ((void)0)
#define __HAL_FLASH_DATA_CACHE_RESET()          ((void)0)

/* ---- GPIO extras (the companion for the LP-AM13E230 takes GPIO from TI's layer) ---- */
#ifndef FR_COMPANION_AM13
#define GPIO_MODE_AF_PP     0x02u
#define GPIO_MODE_AF_OD     0x12u
#define GPIO_MODE_EVT_RISING         0x10010000u
#define GPIO_MODE_EVT_FALLING        0x10020000u
#define GPIO_MODE_EVT_RISING_FALLING 0x10030000u
#define GPIO_MODE_ANALOG_ADC_CONTROL 0x0Bu
#define IS_GPIO_PIN_ACTION(a) (((a) == GPIO_PIN_RESET) || ((a) == GPIO_PIN_SET))
HAL_StatusTypeDef HAL_GPIO_LockPin(GPIO_TypeDef *port, uint32_t pin);
#define __HAL_GPIO_EXTI_GET_FLAG(p)       (DL_GPIO_getRawInterruptStatus(GPIOA, (p)) ? 1u : 0u)
#define __HAL_GPIO_EXTI_GET_IT(p)         (DL_GPIO_getEnabledInterruptStatus(GPIOA, (p)) ? 1u : 0u)
#define __HAL_GPIO_EXTI_CLEAR_FLAG(p)     DL_GPIO_clearInterruptStatus(GPIOA, (p))
#define __HAL_GPIO_EXTI_CLEAR_IT(p)       DL_GPIO_clearInterruptStatus(GPIOA, (p))
#define __HAL_GPIO_EXTI_GENERATE_SWIT(p)  ((void)(p))
#endif


/* ---- CRC: software, on any chip. Default is ST's: polynomial 0x04C11DB7, start value 0xFFFFFFFF, no reflection ---- */
typedef struct { uint32_t dummy; } CRC_TypeDef;
#define CRC ((CRC_TypeDef *)0)
#define DEFAULT_POLYNOMIAL_ENABLE  1u
#define DEFAULT_POLYNOMIAL_DISABLE 0u
#define DEFAULT_INIT_VALUE_ENABLE  1u
#define DEFAULT_INIT_VALUE_DISABLE 0u
#define CRC_POLYLENGTH_32B 0u
#define CRC_POLYLENGTH_16B 8u
#define CRC_POLYLENGTH_8B  16u
#define CRC_POLYLENGTH_7B  24u
#define CRC_INPUTDATA_INVERSION_NONE     0u
#define CRC_INPUTDATA_INVERSION_BYTE     32u
#define CRC_INPUTDATA_INVERSION_HALFWORD 64u
#define CRC_INPUTDATA_INVERSION_WORD     96u
#define CRC_OUTPUTDATA_INVERSION_DISABLE 0u
#define CRC_OUTPUTDATA_INVERSION_ENABLE  128u
#define CRC_INPUTDATA_FORMAT_UNDEFINED 0u
#define CRC_INPUTDATA_FORMAT_BYTES     1u
#define CRC_INPUTDATA_FORMAT_HALFWORDS 2u
#define CRC_INPUTDATA_FORMAT_WORDS     3u
typedef struct { uint8_t DefaultPolynomialUse, DefaultInitValueUse; uint32_t GeneratingPolynomial, CRCLength, InitValue, InputDataInversionMode, OutputDataInversionMode; } CRC_InitTypeDef;
typedef struct { CRC_TypeDef *Instance; CRC_InitTypeDef Init; HAL_LockTypeDef Lock; volatile uint32_t State; uint32_t InputDataFormat; uint32_t fr_crc; } CRC_HandleTypeDef;
HAL_StatusTypeDef HAL_CRC_Init(CRC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_CRC_DeInit(CRC_HandleTypeDef *h);
uint32_t HAL_CRC_Accumulate(CRC_HandleTypeDef *h, uint32_t *buf, uint32_t len);
uint32_t HAL_CRC_Calculate(CRC_HandleTypeDef *h, uint32_t *buf, uint32_t len);
void HAL_CRC_MspInit(CRC_HandleTypeDef *h);
#define __HAL_CRC_DR_RESET(h) ((h)->fr_crc = 0xFFFFFFFFu)
#define __HAL_CRC_INITIAL_CRC_CONFIG(h, v) ((h)->Init.InitValue = (v))
HAL_StatusTypeDef HAL_CRCEx_Polynomial_Set(CRC_HandleTypeDef *h, uint32_t pol, uint32_t length);
HAL_StatusTypeDef HAL_CRCEx_Input_Data_Reverse(CRC_HandleTypeDef *h, uint32_t mode);
HAL_StatusTypeDef HAL_CRCEx_Output_Data_Reverse(CRC_HandleTypeDef *h, uint32_t mode);

/* ---- RTC: a calendar counted from the tick, in RAM (the chip's RTC is not used; time is lost at reset) ---- */
typedef struct { uint8_t Hours, Minutes, Seconds, TimeFormat; uint32_t SubSeconds, SecondFraction, DayLightSaving, StoreOperation; } RTC_TimeTypeDef;
typedef struct { uint8_t WeekDay, Month, Date, Year; } RTC_DateTypeDef;
typedef struct { RTC_TimeTypeDef AlarmTime; uint32_t AlarmMask, AlarmSubSecondMask, AlarmDateWeekDaySel; uint8_t AlarmDateWeekDay; uint32_t Alarm; } RTC_AlarmTypeDef;
typedef struct { void *Instance; RTC_InitTypeDef Init; volatile uint32_t State; } RTC_HandleTypeDef;

#define RTC_FORMAT_BIN 0u
#define RTC_FORMAT_BCD 1u
#define RTC_HOURFORMAT_24 0u
#define RTC_HOURFORMAT_12 0x40u
#define RTC_DAYLIGHTSAVING_NONE 0u
#define RTC_STOREOPERATION_RESET 0u
#define RTC_STOREOPERATION_SET 1u
#define RTC_ALARM_A 0x100u
#define RTC_ALARM_B 0x200u
#define RTC_ALARMMASK_NONE 0u
#define RTC_ALARMMASK_DATEWEEKDAY 0x80000000u
#define RTC_ALARMMASK_HOURS 0x00800000u
#define RTC_ALARMMASK_MINUTES 0x00008000u
#define RTC_ALARMMASK_SECONDS 0x00000080u
#define RTC_ALARMMASK_ALL 0x80808080u
#define RTC_ALARMDATEWEEKDAYSEL_DATE 0u
#define RTC_ALARMSUBSECONDMASK_ALL 0u
#define RTC_WEEKDAY_MONDAY 1u
#define RTC_WEEKDAY_TUESDAY 2u
#define RTC_WEEKDAY_WEDNESDAY 3u
#define RTC_WEEKDAY_THURSDAY 4u
#define RTC_WEEKDAY_FRIDAY 5u
#define RTC_WEEKDAY_SATURDAY 6u
#define RTC_WEEKDAY_SUNDAY 7u
#define RTC_MONTH_JANUARY 1u
#define RTC_MONTH_FEBRUARY 2u
#define RTC_MONTH_MARCH 3u
#define RTC_MONTH_APRIL 4u
#define RTC_MONTH_MAY 5u
#define RTC_MONTH_JUNE 6u
#define RTC_MONTH_JULY 7u
#define RTC_MONTH_AUGUST 8u
#define RTC_MONTH_SEPTEMBER 9u
#define RTC_MONTH_OCTOBER 0x10u
#define RTC_MONTH_NOVEMBER 0x11u
#define RTC_MONTH_DECEMBER 0x12u
#define RTC_OUTPUT_DISABLE 0u
#define RTC_OUTPUT_POLARITY_HIGH 0u
#define RTC_OUTPUT_TYPE_OPENDRAIN 0u
#define RTC_OUTPUT_REMAP_NONE 0u
#define RTC_TR_PM 0u
#define RTC_HOURFORMAT12_AM 0u
#define RTC_HOURFORMAT12_PM 1u
#define RTC_BKP_DR0 0u
#define RTC_BKP_DR1 1u
#define RTC_BKP_DR2 2u
#define RTC_BKP_DR3 3u
#define RTC_BKP_DR4 4u
#define RTC_BKP_DR5 5u
#define RTC_BKP_DR6 6u
#define RTC_BKP_DR7 7u
#define RTC_BKP_DR8 8u
#define RTC_BKP_DR9 9u
#define RTC_BKP_DR10 10u
#define RTC_BKP_DR11 11u
#define RTC_BKP_DR12 12u
#define RTC_BKP_DR13 13u
#define RTC_BKP_DR14 14u
#define RTC_BKP_DR15 15u
#define RTC_BKP_DR16 16u
#define RTC_BKP_DR17 17u
#define RTC_BKP_DR18 18u
#define RTC_BKP_DR19 19u
#define RTC_BKP_DR20 20u
#define RTC_BKP_DR21 21u
#define RTC_BKP_DR22 22u
#define RTC_BKP_DR23 23u
#define RTC_BKP_DR24 24u
#define RTC_BKP_DR25 25u
#define RTC_BKP_DR26 26u
#define RTC_BKP_DR27 27u
#define RTC_BKP_DR28 28u
#define RTC_BKP_DR29 29u
#define RTC_BKP_DR30 30u
#define RTC_BKP_DR31 31u
HAL_StatusTypeDef HAL_RTC_Init(RTC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RTC_DeInit(RTC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RTC_SetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, uint32_t fmt);
HAL_StatusTypeDef HAL_RTC_GetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, uint32_t fmt);
HAL_StatusTypeDef HAL_RTC_SetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *d, uint32_t fmt);
HAL_StatusTypeDef HAL_RTC_GetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *d, uint32_t fmt);
HAL_StatusTypeDef HAL_RTC_SetAlarm(RTC_HandleTypeDef *h, RTC_AlarmTypeDef *a, uint32_t fmt);
HAL_StatusTypeDef HAL_RTC_SetAlarm_IT(RTC_HandleTypeDef *h, RTC_AlarmTypeDef *a, uint32_t fmt);
HAL_StatusTypeDef HAL_RTC_DeactivateAlarm(RTC_HandleTypeDef *h, uint32_t alarm);
HAL_StatusTypeDef HAL_RTC_WaitForSynchro(RTC_HandleTypeDef *h);
void HAL_RTC_AlarmIRQHandler(RTC_HandleTypeDef *h);
void HAL_RTC_AlarmAEventCallback(RTC_HandleTypeDef *h);
void HAL_RTC_MspInit(RTC_HandleTypeDef *h);
void HAL_RTCEx_BKUPWrite(RTC_HandleTypeDef *h, uint32_t reg, uint32_t data);
uint32_t HAL_RTCEx_BKUPRead(RTC_HandleTypeDef *h, uint32_t reg);
#ifdef __MSPM0L2228__
HAL_StatusTypeDef HAL_RTC_GetAlarm(RTC_HandleTypeDef *h, RTC_AlarmTypeDef *a, uint32_t alarm, uint32_t fmt);
HAL_StatusTypeDef HAL_RTCEx_SetTimeStamp(RTC_HandleTypeDef *h, uint32_t edge, uint32_t pin);
uint32_t HAL_RTCEx_GetWakeUpTimer(RTC_HandleTypeDef *h);
void HAL_RTCEx_AlarmBEventCallback(RTC_HandleTypeDef *h);
void HAL_RTC_MspDeInit(RTC_HandleTypeDef *h);
void HAL_RTCEx_Tamper2EventCallback(RTC_HandleTypeDef *h);
#endif
uint8_t RTC_ByteToBcd2(uint8_t v);
uint8_t RTC_Bcd2ToByte(uint8_t v);
void fr_rtc_poll(void);


#define DAC_ALIGN_12B_R 0u
#define DAC_ALIGN_12B_L 4u
#define DAC_ALIGN_8B_R 8u
#define DAC1_CHANNEL_1 0u
#define DAC_CHANNEL_1 0u
#define DAC_CHANNEL_2 0x10u

/* ---- calls with no counterpart on the chip or no work to do here: accepted and listed in the call table as "no effect" or "not supported" ---- */
HAL_StatusTypeDef HAL_TIM_ConfigClockSource(TIM_HandleTypeDef *h, TIM_ClockConfigTypeDef *c);
HAL_StatusTypeDef HAL_TIMEx_MasterConfigSynchronization(TIM_HandleTypeDef *h, TIM_MasterConfigTypeDef *c);
HAL_StatusTypeDef HAL_TIMEx_ConfigBreakDeadTime(TIM_HandleTypeDef *h, TIM_BreakDeadTimeConfigTypeDef *c);
void HAL_TIMEx_BreakCallback(TIM_HandleTypeDef *h);                                  /* weak: the fault input became active (stm32_hal_timex.inc) */
void HAL_TIMEx_Break2Callback(TIM_HandleTypeDef *h);
void fr_tim_moe_enable(TIM_HandleTypeDef *h);                                          /* __HAL_TIM_MOE_ENABLE: releases a latched fault */
#define __HAL_TIM_MOE_ENABLE(h) fr_tim_moe_enable(h)
HAL_StatusTypeDef HAL_TIMEx_PWMN_Start(TIM_HandleTypeDef *h, uint32_t ch);          /* complementary output with dead time on the chip's advanced timer (stm32_hal_timex.inc) */
HAL_StatusTypeDef HAL_TIMEx_PWMN_Stop(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIMEx_OCN_Start(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIMEx_OCN_Stop(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_SlaveConfigSynchro(TIM_HandleTypeDef *h, TIM_SlaveConfigTypeDef *c);
HAL_StatusTypeDef HAL_TIM_SlaveConfigSynchronization(TIM_HandleTypeDef *h, TIM_SlaveConfigTypeDef *c);
HAL_StatusTypeDef HAL_TIM_SlaveConfigSynchro_IT(TIM_HandleTypeDef *h, TIM_SlaveConfigTypeDef *c);
HAL_StatusTypeDef HAL_TIMEx_TISelection(TIM_HandleTypeDef *h, uint32_t sel, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_IC_DeInit(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_OC_Start(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_OC_Stop(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_PWM_Start_DMA(TIM_HandleTypeDef *h, uint32_t ch, uint32_t *data, uint16_t n);
HAL_StatusTypeDef HAL_TIM_PWM_Stop_DMA(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_OnePulse_Init(TIM_HandleTypeDef *h, uint32_t mode);
HAL_StatusTypeDef HAL_TIM_OnePulse_ConfigChannel(TIM_HandleTypeDef *h, TIM_OnePulse_InitTypeDef *c, uint32_t out, uint32_t in);
HAL_StatusTypeDef HAL_TIM_OnePulse_Start(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_OnePulse_Stop(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_DMABurst_WriteStart(TIM_HandleTypeDef *h, uint32_t base, uint32_t src, uint32_t *buf, uint32_t len);
HAL_StatusTypeDef HAL_TIM_DMABurst_WriteStop(TIM_HandleTypeDef *h, uint32_t src);
void HAL_TIM_MspPostInit(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_I2CEx_ConfigAnalogFilter(I2C_HandleTypeDef *h, uint32_t f);
HAL_StatusTypeDef HAL_I2CEx_ConfigDigitalFilter(I2C_HandleTypeDef *h, uint32_t f);
HAL_StatusTypeDef HAL_I2CEx_EnableFastModePlus(uint32_t pins);
HAL_StatusTypeDef HAL_I2CEx_DisableFastModePlus(uint32_t pins);
HAL_StatusTypeDef HAL_I2CEx_EnableWakeUp(I2C_HandleTypeDef *h);
HAL_StatusTypeDef HAL_I2CEx_DisableWakeUp(I2C_HandleTypeDef *h);
HAL_StatusTypeDef HAL_I2C_Slave_Transmit(I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to);
HAL_StatusTypeDef HAL_I2C_Slave_Receive(I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to);
HAL_StatusTypeDef HAL_I2C_Slave_Transmit_IT(I2C_HandleTypeDef *h, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_I2C_Slave_Receive_IT(I2C_HandleTypeDef *h, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_I2C_Slave_Transmit_DMA(I2C_HandleTypeDef *h, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_I2C_Slave_Receive_DMA(I2C_HandleTypeDef *h, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_I2C_EnableListen_IT(I2C_HandleTypeDef *h);
HAL_StatusTypeDef HAL_I2C_DisableListen_IT(I2C_HandleTypeDef *h);
HAL_StatusTypeDef HAL_I2C_Slave_Seq_Transmit_IT(I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t opt);
HAL_StatusTypeDef HAL_I2C_Slave_Seq_Receive_IT(I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t opt);
HAL_StatusTypeDef HAL_I2C_Slave_Sequential_Transmit_IT(I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t opt);
HAL_StatusTypeDef HAL_I2C_Slave_Sequential_Receive_IT(I2C_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t opt);
HAL_StatusTypeDef HAL_I2C_Master_Seq_Transmit_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t opt);
HAL_StatusTypeDef HAL_I2C_Master_Seq_Receive_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t opt);
HAL_StatusTypeDef HAL_I2C_Master_Sequential_Transmit_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t opt);
HAL_StatusTypeDef HAL_I2C_Master_Sequential_Receive_IT(I2C_HandleTypeDef *h, uint16_t a, uint8_t *d, uint16_t n, uint32_t opt);
void HAL_I2C_SlaveTxCpltCallback(I2C_HandleTypeDef *h);
void HAL_I2C_SlaveRxCpltCallback(I2C_HandleTypeDef *h);
void HAL_I2C_AddrCallback(I2C_HandleTypeDef *h, uint8_t dir, uint16_t addr);
void HAL_I2C_ListenCpltCallback(I2C_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UARTEx_DisableFifoMode(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UARTEx_EnableFifoMode(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UARTEx_SetTxFifoThreshold(UART_HandleTypeDef *h, uint32_t t);
HAL_StatusTypeDef HAL_UARTEx_SetRxFifoThreshold(UART_HandleTypeDef *h, uint32_t t);
HAL_StatusTypeDef HAL_UARTEx_ReceiveToIdle(UART_HandleTypeDef *h, uint8_t *d, uint16_t n, uint16_t *got, uint32_t to);
HAL_StatusTypeDef HAL_UARTEx_ReceiveToIdle_IT(UART_HandleTypeDef *h, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_UARTEx_ReceiveToIdle_DMA(UART_HandleTypeDef *h, uint8_t *d, uint16_t n);
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *h, uint16_t n);
HAL_StatusTypeDef HAL_UARTEx_StopModeWakeUpSourceConfig(UART_HandleTypeDef *h, UART_WakeUpTypeDef w);
HAL_StatusTypeDef HAL_UARTEx_EnableStopMode(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UARTEx_DisableStopMode(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UART_DeInit(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UART_AbortReceive(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UART_AbortTransmit(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UART_Abort_IT(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UART_DMAStop(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UART_DMAPause(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UART_DMAResume(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_HalfDuplex_Init(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LIN_Init(UART_HandleTypeDef *h, uint32_t brk);
HAL_StatusTypeDef HAL_MultiProcessor_Init(UART_HandleTypeDef *h, uint8_t addr, uint32_t len);
void HAL_UART_IRQHandler(UART_HandleTypeDef *h);
void HAL_UART_AbortCpltCallback(UART_HandleTypeDef *h);
void HAL_UART_AbortTransmitCpltCallback(UART_HandleTypeDef *h);
void HAL_UART_AbortReceiveCpltCallback(UART_HandleTypeDef *h);
void HAL_UART_RxHalfCpltCallback(UART_HandleTypeDef *h);
void HAL_UART_TxHalfCpltCallback(UART_HandleTypeDef *h);
uint32_t HAL_UART_GetError(UART_HandleTypeDef *h);
void HAL_UART_MspDeInit(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RTCEx_SetWakeUpTimer_IT(RTC_HandleTypeDef *h, uint32_t counter, uint32_t clock);
HAL_StatusTypeDef HAL_RTCEx_SetWakeUpTimer(RTC_HandleTypeDef *h, uint32_t counter, uint32_t clock);
HAL_StatusTypeDef HAL_RTCEx_DeactivateWakeUpTimer(RTC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RTCEx_SetTamper_IT(RTC_HandleTypeDef *h, void *t);
HAL_StatusTypeDef HAL_RTCEx_DeactivateTamper(RTC_HandleTypeDef *h, uint32_t tamper);
HAL_StatusTypeDef HAL_RTCEx_SetTimeStamp_IT(RTC_HandleTypeDef *h, uint32_t edge, uint32_t pin);
HAL_StatusTypeDef HAL_RTCEx_DeactivateTimeStamp(RTC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RTCEx_GetTimeStamp(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, RTC_DateTypeDef *d, uint32_t fmt);
void HAL_RTCEx_TamperIRQHandler(RTC_HandleTypeDef *h);
void HAL_RTCEx_TimeStampIRQHandler(RTC_HandleTypeDef *h);
void HAL_RTCEx_WakeUpTimerIRQHandler(RTC_HandleTypeDef *h);
void HAL_RTCEx_WakeUpTimerEventCallback(RTC_HandleTypeDef *h);
void HAL_RTCEx_TimeStampEventCallback(RTC_HandleTypeDef *h);
void HAL_RTCEx_Tamper1EventCallback(RTC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_PWR_ConfigPVD(void *c);
void HAL_PWR_PVDCallback(void);
void HAL_SYSCFG_StrobeDBattpinsConfig(uint32_t pins);
/* VREFBUF (STM32G4): the 2.5 V scale turns on the chip's internal 2.5 V reference and the layer's ADC (and the DAC where the chip has one) reads against it; the
   2.048 V and 2.9 V scales return HAL_ERROR (README, "VREFBUF and the MSI PLL mode"). The voltage of a scale depends on the ST family, which the project's chip define names
   (-DSTM32G431xx and the like); only the G4 table is known here, so any other family has no scale voltage and Enable returns HAL_ERROR.
   ST's values on the G4: scale 0, 1, 2 are 2.048, 2.5 and 2.9 V. */
#define SYSCFG_VREFBUF_VOLTAGE_SCALE0 0x00000000u
#define SYSCFG_VREFBUF_VOLTAGE_SCALE1 0x00000010u
#define SYSCFG_VREFBUF_VOLTAGE_SCALE2 0x00000020u
#define SYSCFG_VREFBUF_HIGH_IMPEDANCE_DISABLE 0x00000000u
#define SYSCFG_VREFBUF_HIGH_IMPEDANCE_ENABLE  0x00000002u
#if defined(STM32G431xx) || defined(STM32G441xx) || defined(STM32G471xx) || defined(STM32G473xx) || defined(STM32G474xx) || defined(STM32G483xx) || defined(STM32G484xx) || \
    defined(STM32G491xx) || defined(STM32G4A1xx) || defined(STM32GBK1CB)
#define FR_VREFBUF_FAMILY_G4 1
#define FR_VREFBUF_MV(s) ((s) == SYSCFG_VREFBUF_VOLTAGE_SCALE0 ? 2048u : (s) == SYSCFG_VREFBUF_VOLTAGE_SCALE1 ? 2500u : (s) == SYSCFG_VREFBUF_VOLTAGE_SCALE2 ? 2900u : 0u)
#else
#define FR_VREFBUF_MV(s) ((void)(s), 0u)         /* family not known: no scale has a voltage the layer can state */
#endif
HAL_StatusTypeDef HAL_SYSCFG_EnableVREFBUF(void);
void HAL_SYSCFG_DisableVREFBUF(void);
void HAL_SYSCFG_VREFBUF_VoltageScalingConfig(uint32_t scale);
void HAL_SYSCFG_VREFBUF_TrimmingConfig(uint32_t trim);
#ifdef FR_BOARD_C1104
void HAL_SYSCFG_VREFBUF_HighImpedanceConfig(uint32_t mode)
  __attribute__((diagnose_if(mode == SYSCFG_VREFBUF_HIGH_IMPEDANCE_ENABLE, "no equivalent on this chip: the C1104's VREF block has no external-reference pin, so an outside reference on VREF+ cannot be used (README, VREFBUF and the MSI PLL mode)", "error")));
#else
void HAL_SYSCFG_VREFBUF_HighImpedanceConfig(uint32_t mode);   /* ENABLE: the ADC reads an outside reference on the VREF+ pad */
#endif
void HAL_RCCEx_EnableMSIPLLMode(void);
void HAL_RCCEx_DisableMSIPLLMode(void);
#define HAL_SYSCFG_EnableIOAnalogSwitchBooster() ((void)0)
#define HAL_SYSCFG_DisableIOAnalogSwitchBooster() ((void)0)
#define HAL_SYSCFG_CCMSRAMErase() ((void)0)
#define HAL_EnableCompensationCell() ((void)0)
#define HAL_DisableCompensationCell() ((void)0)
#define HAL_EnableDBGSleepMode() ((void)0)
#define HAL_DisableDBGSleepMode() ((void)0)
#define HAL_EnableDBGStopMode() ((void)0)
#define HAL_DisableDBGStopMode() ((void)0)
#define HAL_EnableDBGStandbyMode() ((void)0)
#define HAL_DisableDBGStandbyMode() ((void)0)
#define HAL_DBGMCU_EnableDBGSleepMode() ((void)0)
#define HAL_DBGMCU_DisableDBGSleepMode() ((void)0)
#define HAL_DBGMCU_EnableDBGStopMode() ((void)0)
#define HAL_DBGMCU_DisableDBGStopMode() ((void)0)
#define HAL_DBGMCU_EnableDBGStandbyMode() ((void)0)
#define HAL_DBGMCU_DisableDBGStandbyMode() ((void)0)
HAL_StatusTypeDef HAL_FLASH_OB_Launch(void);
HAL_StatusTypeDef HAL_FLASH_OB_Lock(void);
HAL_StatusTypeDef HAL_FLASH_OB_Unlock(void);
HAL_StatusTypeDef HAL_FLASHEx_OBProgram(void *init);
void HAL_FLASHEx_OBGetConfig(void *init);
HAL_StatusTypeDef HAL_FLASHEx_Erase_IT(FLASH_EraseInitTypeDef *e);
HAL_StatusTypeDef HAL_FLASH_Program_IT(uint32_t type, uint32_t addr, uint64_t data);
void HAL_FLASH_IRQHandler(void);
void HAL_FLASH_EndOfOperationCallback(uint32_t v);
void HAL_FLASH_OperationErrorCallback(uint32_t v);
#define __HAL_FLASH_GET_FLAG(f) 0u
#define __HAL_FLASH_CLEAR_FLAG(f) ((void)(f))
#define __HAL_FLASH_ENABLE_IT(f) ((void)(f))
#define __HAL_FLASH_DISABLE_IT(f) ((void)(f))
HAL_StatusTypeDef HAL_PWREx_EnterSTOP2Mode(uint8_t entry);
HAL_StatusTypeDef HAL_PWREx_EnterSHUTDOWNMode(void);

/* ---- WWDG on the second watchdog timer (WWDT1) ---- */
typedef struct { void *Instance; WWDG_InitTypeDef Init; } WWDG_HandleTypeDef;
HAL_StatusTypeDef HAL_WWDG_Init(WWDG_HandleTypeDef *h);
HAL_StatusTypeDef HAL_WWDG_Refresh(WWDG_HandleTypeDef *h);
void HAL_WWDG_IRQHandler(WWDG_HandleTypeDef *h);
void HAL_WWDG_EarlyWakeupCallback(WWDG_HandleTypeDef *h);
void HAL_WWDG_MspInit(WWDG_HandleTypeDef *h);
#define __HAL_WWDG_GET_FLAG(h, f) 0u
#define __HAL_WWDG_CLEAR_FLAG(h, f) ((void)(f))
#define __HAL_WWDG_ENABLE_IT(h, i) ((void)(i))

/* ---- DAC12 (the LP-MSPM0G3507 has one; the LP-MSPM0G5187 has none and the calls return HAL_ERROR) ---- */
typedef struct { void *Instance; volatile uint32_t State, ErrorCode; struct __DMA_HandleTypeDef *DMA_Handle1, *DMA_Handle2; } DAC_HandleTypeDef;
HAL_StatusTypeDef HAL_DAC_Init(DAC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_DAC_DeInit(DAC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_DAC_ConfigChannel(DAC_HandleTypeDef *h, DAC_ChannelConfTypeDef *c, uint32_t ch);
HAL_StatusTypeDef HAL_DAC_Start(DAC_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_DAC_Stop(DAC_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_DAC_SetValue(DAC_HandleTypeDef *h, uint32_t ch, uint32_t align, uint32_t data);
uint32_t HAL_DAC_GetValue(DAC_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_DAC_Start_DMA(DAC_HandleTypeDef *h, uint32_t ch, uint32_t *data, uint32_t n, uint32_t align);
HAL_StatusTypeDef HAL_DAC_Stop_DMA(DAC_HandleTypeDef *h, uint32_t ch);
void HAL_DAC_MspInit(DAC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_DACEx_SetUserTrimming(DAC_HandleTypeDef *h, DAC_ChannelConfTypeDef *c, uint32_t ch, uint32_t trim);
HAL_StatusTypeDef HAL_DACEx_TriangleWaveGenerate(DAC_HandleTypeDef *h, uint32_t ch, uint32_t amp);
HAL_StatusTypeDef HAL_DACEx_NoiseWaveGenerate(DAC_HandleTypeDef *h, uint32_t ch, uint32_t amp);
HAL_StatusTypeDef HAL_DACEx_DualSetValue(DAC_HandleTypeDef *h, uint32_t align, uint32_t d1, uint32_t d2);

void HAL_DAC_IRQHandler(DAC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_AnalogWDGConfig(ADC_HandleTypeDef *h, ADC_AnalogWDGConfTypeDef *c);
void HAL_RCCEx_GetPeriphCLKConfig(RCC_PeriphCLKInitTypeDef *p);

/* ---- DWT cycle counter and CoreDebug: the Cortex-M0+ has neither (the Cortex-M33 has both, so the companion for the LP-AM13E230 leaves them out); CYCCNT is read from SysTick (CPU cycles since start, 32 bits) ---- */
typedef struct { volatile uint32_t CTRL, CYCCNT, CPICNT, EXCCNT, SLEEPCNT, LSUCNT, FOLDCNT, PCSR; } FR_DWT_TypeDef;
typedef struct { volatile uint32_t DHCSR, DCRSR, DCRDR, DEMCR; } FR_CoreDebug_TypeDef;
#if !defined(FR_COMPANION_AM13) && !defined(__MSPM33C321A__)   /* the Cortex-M33 has the real DWT and CoreDebug */
FR_DWT_TypeDef *fr_dwt(void);
extern FR_CoreDebug_TypeDef fr_coredebug;
#define DWT fr_dwt()
#define CoreDebug (&fr_coredebug)
#define CoreDebug_DEMCR_TRCENA_Msk 0x01000000u
#define DWT_CTRL_CYCCNTENA_Msk 1u
#define DWT_CTRL_CYCCNTENA_Pos 0u
#endif

#ifdef __cplusplus
}
#endif
#endif

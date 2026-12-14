/* ST's LPTIM on the two small boards: a pulse counter on one of the chip's general-purpose timers in edge-count mode (stm32_hal_lptim.inc).
   LPTIM1 is TIMG1 on the LP-MSPM0L1306 and TIMG8 on the LP-MSPM0C1104. Included by stm32_hal_mspm0.h when FR_SMALL is set. */
#ifndef FR_LPTIM_H
#define FR_LPTIM_H
#undef LPTIM_InitTypeDef
#undef LPTIM_TypeDef
typedef GPTIMER_Regs LPTIM_TypeDef;
#ifdef FR_BOARD_L1306
#define LPTIM1 ((LPTIM_TypeDef *)TIMG1_BASE)
#define FR_LPTIM_IRQn TIMG1_INT_IRQn
#define FR_LPTIM_PINCM IOMUX_PINCM15                       /* PA14, the S2 button: TIMG1_CCP0 */
#define FR_LPTIM_PF IOMUX_PINCM15_PF_TIMG1_CCP0
#else
#define LPTIM1 ((LPTIM_TypeDef *)TIMG8_BASE)
#define FR_LPTIM_IRQn TIMG8_INT_IRQn
#define FR_LPTIM_PINCM IOMUX_PINCM1                        /* PA0: TIMG8_CCP0 */
#define FR_LPTIM_PF IOMUX_PINCM1_PF_TIMG8_CCP0
#endif
typedef struct {
  struct { uint32_t Source, Prescaler; } Clock;
  struct { uint32_t Polarity, SampleTime; } UltraLowPowerClock;
  struct { uint32_t Source, ActiveEdge, SampleTime; } Trigger;
  uint32_t OutputPolarity, UpdateMode, CounterSource, Input1Source, Input2Source, RepetitionCounter;
} LPTIM_InitTypeDef;
typedef struct __LPTIM_HandleTypeDef {
  LPTIM_TypeDef *Instance; LPTIM_InitTypeDef Init; HAL_LockTypeDef Lock; volatile uint32_t State;
  uint32_t fr_period; volatile uint32_t fr_wraps;           /* the chip timer counts 16 bits; wraps counted in the interrupt make a 32-bit total */
} LPTIM_HandleTypeDef;
#define LPTIM_CLOCKSOURCE_APBCLOCK_LPOSC 0u
#define LPTIM_CLOCKSOURCE_ULPTIM 1u
#define LPTIM_PRESCALER_DIV1 0u
#define LPTIM_CLOCKPOLARITY_RISING 0u
#define LPTIM_CLOCKPOLARITY_FALLING 1u
#define LPTIM_CLOCKPOLARITY_RISING_FALLING 2u
#define LPTIM_CLOCKSAMPLETIME_DIRECTTRANSITION 0u
#define LPTIM_TRIGSOURCE_SOFTWARE 0xFFFFFFFFu
#define LPTIM_OUTPUTPOLARITY_HIGH 0u
#define LPTIM_OUTPUTPOLARITY_LOW 1u
#define LPTIM_UPDATE_IMMEDIATE 0u
#define LPTIM_UPDATE_ENDOFPERIOD 1u
#define LPTIM_COUNTERSOURCE_INTERNAL 0u
#define LPTIM_COUNTERSOURCE_EXTERNAL 1u
#define LPTIM_INPUT1SOURCE_GPIO 0u
#define LPTIM_INPUT2SOURCE_GPIO 0u
#define LPTIM_IT_ARRM 2u
#define LPTIM_IT_ARROK 16u
#define LPTIM_FLAG_ARRM 2u
HAL_StatusTypeDef HAL_LPTIM_Init(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_DeInit(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_MspInit(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_MspDeInit(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_Counter_Start(LPTIM_HandleTypeDef *h, uint32_t Period);
HAL_StatusTypeDef HAL_LPTIM_Counter_Start_IT(LPTIM_HandleTypeDef *h, uint32_t Period);
HAL_StatusTypeDef HAL_LPTIM_Counter_Stop(LPTIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_LPTIM_Counter_Stop_IT(LPTIM_HandleTypeDef *h);
uint32_t HAL_LPTIM_ReadCounter(LPTIM_HandleTypeDef *h);
uint32_t HAL_LPTIM_ReadAutoReload(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_AutoReloadMatchCallback(LPTIM_HandleTypeDef *h);
void HAL_LPTIM_IRQHandler(LPTIM_HandleTypeDef *h);
void fr_lptim_it(LPTIM_HandleTypeDef *h, uint32_t it, int on);
#define __HAL_LPTIM_ENABLE_IT(h, it)  fr_lptim_it((h), (it), 1)
#define __HAL_LPTIM_DISABLE_IT(h, it) fr_lptim_it((h), (it), 0)
#define __HAL_LPTIM_CLEAR_FLAG(h, f)  ((void)DL_Timer_clearInterruptStatus((h)->Instance, DL_TIMER_INTERRUPT_LOAD_EVENT | DL_TIMER_INTERRUPT_ZERO_EVENT))
#endif

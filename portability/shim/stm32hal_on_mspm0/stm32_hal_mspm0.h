/* STM32 HAL on MSPM0 DriverLib: thin shim for the LP-MSPM0G3507.
 *
 * Force-include this header (or let stm32g0xx_hal.h, stm32f4xx_hal.h, stm32l4xx_hal.h or stm32g4xx_hal.h
 * in include/ pull it in) and link stm32_hal_mspm0.c. The application source stays as ST wrote it, except
 * what the table (docs/porting/stm32-hal.md) lists: delete the _it.c interrupt handlers, the Msp callbacks
 * and SystemClock_Config; the clock stays at SysConfig's 32 MHz default.
 *
 * Every line here is one row of data/porting/apis/stm32-hal.json. Names and enums follow ST's HAL so the
 * code compiles; behavior follows MSPM0 hardware, and the places where the two differ are in the table.
 * Pin routing for peripherals lives in the FR_* macros below, one line per pin; change them for another board.
 */
#ifndef STM32_HAL_MSPM0_H
#define STM32_HAL_MSPM0_H

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <ti/devices/msp/msp.h>
#include <ti/driverlib/driverlib.h>
#include <ti/driverlib/m0p/dl_core.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FR_HAL_MSPM0 1
#ifndef FR_CPUCLK_HZ
#define FR_CPUCLK_HZ 32000000u          /* SysConfig default; HAL_Init's SysTick and every divider use this */
#endif

typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;
typedef enum { HAL_UNLOCKED = 0, HAL_LOCKED = 1 } HAL_LockTypeDef;
#define HAL_MAX_DELAY 0xFFFFFFFFu
#define UNUSED(x) ((void)(x))
#define __HAL_LOCK(h)   do { (void)(h); } while (0)
#define __HAL_UNLOCK(h) do { (void)(h); } while (0)
#define __IO volatile
#define __weak __attribute__((weak))
#define __HAL_RCC_GPIOA_CLK_ENABLE() DL_GPIO_enablePower(GPIOA)
#define __HAL_RCC_GPIOB_CLK_ENABLE() DL_GPIO_enablePower(GPIOB)
#define __HAL_RCC_GPIOC_CLK_ENABLE() do {} while (0)  /* no port C on this chip */

/* ---- system and time ---- */
HAL_StatusTypeDef HAL_Init(void);
void HAL_IncTick(void);
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t ms);
void HAL_NVIC_SetPriority(IRQn_Type irq, uint32_t preempt, uint32_t sub);
#define HAL_NVIC_EnableIRQ(i)  NVIC_EnableIRQ(i)
#define HAL_NVIC_DisableIRQ(i) NVIC_DisableIRQ(i)
#define HAL_NVIC_SystemReset() NVIC_SystemReset()
/* EXTI vectors: every GPIO interrupt on this chip arrives in one GROUP1 vector */
#define EXTI0_IRQn      GPIOA_INT_IRQn
#define EXTI0_1_IRQn    GPIOA_INT_IRQn
#define EXTI2_3_IRQn    GPIOA_INT_IRQn
#define EXTI4_15_IRQn   GPIOA_INT_IRQn
#define EXTI9_5_IRQn    GPIOA_INT_IRQn
#define EXTI15_10_IRQn  GPIOA_INT_IRQn

/* ---- GPIO and EXTI ---- */
typedef GPIO_Regs GPIO_TypeDef;
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET = 1 } GPIO_PinState;
#define GPIO_PIN_0  (1u<<0)
#define GPIO_PIN_1  (1u<<1)
#define GPIO_PIN_2  (1u<<2)
#define GPIO_PIN_3  (1u<<3)
#define GPIO_PIN_4  (1u<<4)
#define GPIO_PIN_5  (1u<<5)
#define GPIO_PIN_6  (1u<<6)
#define GPIO_PIN_7  (1u<<7)
#define GPIO_PIN_8  (1u<<8)
#define GPIO_PIN_9  (1u<<9)
#define GPIO_PIN_10 (1u<<10)
#define GPIO_PIN_11 (1u<<11)
#define GPIO_PIN_12 (1u<<12)
#define GPIO_PIN_13 (1u<<13)
#define GPIO_PIN_14 (1u<<14)
#define GPIO_PIN_15 (1u<<15)
#define GPIO_PIN_16 (1u<<16)
#define GPIO_PIN_17 (1u<<17)
#define GPIO_PIN_18 (1u<<18)
#define GPIO_PIN_19 (1u<<19)
#define GPIO_PIN_20 (1u<<20)
#define GPIO_PIN_21 (1u<<21)
#define GPIO_PIN_22 (1u<<22)
#define GPIO_PIN_23 (1u<<23)
#define GPIO_PIN_24 (1u<<24)
#define GPIO_PIN_25 (1u<<25)
#define GPIO_PIN_26 (1u<<26)
#define GPIO_PIN_27 (1u<<27)
#define GPIO_PIN_28 (1u<<28)
#define GPIO_PIN_29 (1u<<29)
#define GPIO_PIN_30 (1u<<30)
#define GPIO_PIN_31 (1u<<31)
#define GPIO_PIN_All 0xFFFFu
#define GPIO_MODE_INPUT          0x00u
#define GPIO_MODE_OUTPUT_PP      0x01u
#define GPIO_MODE_OUTPUT_OD      0x11u
#define GPIO_MODE_ANALOG         0x03u
#define GPIO_MODE_IT_RISING          0x10110000u
#define GPIO_MODE_IT_FALLING         0x10210000u
#define GPIO_MODE_IT_RISING_FALLING  0x10310000u
#define GPIO_NOPULL   0u
#define GPIO_PULLUP   1u
#define GPIO_PULLDOWN 2u
#define GPIO_SPEED_FREQ_LOW       0u
#define GPIO_SPEED_FREQ_MEDIUM    1u
#define GPIO_SPEED_FREQ_HIGH      2u
#define GPIO_SPEED_FREQ_VERY_HIGH 3u
typedef struct { uint32_t Pin, Mode, Pull, Speed, Alternate; } GPIO_InitTypeDef;
void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *init);
void HAL_GPIO_DeInit(GPIO_TypeDef *port, uint32_t pin);
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint32_t pin, GPIO_PinState s);
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint32_t pin);
void HAL_GPIO_TogglePin(GPIO_TypeDef *port, uint32_t pin);
void HAL_GPIO_EXTI_IRQHandler(uint16_t pin);
void HAL_GPIO_EXTI_Callback(uint16_t pin);
void HAL_GPIO_EXTI_Rising_Callback(uint16_t pin);
void HAL_GPIO_EXTI_Falling_Callback(uint16_t pin);

/* ---- UART: blocking, interrupt, DMA ---- */
typedef UART_Regs USART_TypeDef;
#define USART1 UART0   /* UART0 is the LaunchPad kit's backchannel (PA10 TX, PA11 RX) */
#define USART2 UART1
#define USART3 UART2
#define LPUART1 UART0
#define UART_WORDLENGTH_8B 8u
#define UART_WORDLENGTH_7B 7u
#define UART_STOPBITS_1 1u
#define UART_STOPBITS_2 2u
#define UART_PARITY_NONE 0u
#define UART_PARITY_EVEN 1u
#define UART_PARITY_ODD  2u
#define UART_MODE_RX 1u
#define UART_MODE_TX 2u
#define UART_MODE_TX_RX 3u
#define UART_HWCONTROL_NONE 0u
#define UART_OVERSAMPLING_16 0u
typedef struct { uint32_t BaudRate, WordLength, StopBits, Parity, Mode, HwFlowCtl, OverSampling; } UART_InitTypeDef;
typedef struct __UART_HandleTypeDef {
  USART_TypeDef *Instance; UART_InitTypeDef Init;
  const uint8_t *pTxBuffPtr; uint16_t TxXferSize; volatile uint16_t TxXferCount;
  uint8_t *pRxBuffPtr; uint16_t RxXferSize; volatile uint16_t RxXferCount;
  volatile uint32_t ErrorCode; volatile uint32_t gState, RxState;
  uint8_t fr_dma_tx, fr_dma_rx;
} UART_HandleTypeDef;
#define HAL_UART_ERROR_NONE 0u
#define HAL_UART_STATE_READY 0x20u
#define HAL_UART_STATE_BUSY_TX 0x21u
#define HAL_UART_STATE_BUSY_RX 0x22u
HAL_StatusTypeDef HAL_UART_Init(UART_HandleTypeDef *h);
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_UART_Receive(UART_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *h, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_UART_Transmit_DMA(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_UART_Receive_DMA(UART_HandleTypeDef *h, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_UART_Abort(UART_HandleTypeDef *h);
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h);
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h);
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h);
#define HAL_UART_GetState(h) ((h)->gState)

/* ---- I2C: blocking controller ---- */
typedef I2C_Regs I2C_TypeDef;
/* I2C1, SPI1 and ADC0 are already DriverLib's own names; I2C1 is the instance wired to PB2 (SCL) and PB3 (SDA) */
#define I2C_MEMADD_SIZE_8BIT  1u
#define I2C_MEMADD_SIZE_16BIT 2u
#define I2C_ADDRESSINGMODE_7BIT 7u
typedef struct { uint32_t ClockSpeed, Timing, OwnAddress1, AddressingMode; } I2C_InitTypeDef;
typedef struct { I2C_TypeDef *Instance; I2C_InitTypeDef Init; volatile uint32_t ErrorCode; } I2C_HandleTypeDef;
#define HAL_I2C_ERROR_NONE 0u
#define HAL_I2C_ERROR_AF   4u   /* no acknowledge */
HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *h);
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *h, uint16_t addr8, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef *h, uint16_t addr8, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *h, uint16_t addr8, uint16_t mem, uint16_t memsz, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h, uint16_t addr8, uint16_t mem, uint16_t memsz, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *h, uint16_t addr8, uint32_t trials, uint32_t timeout);
#define HAL_I2C_GetError(h) ((h)->ErrorCode)

/* ---- SPI: blocking controller ---- */
typedef SPI_Regs SPI_TypeDef;
#define SPI_MODE_MASTER 1u
#define SPI_DIRECTION_2LINES 0u
#define SPI_DATASIZE_8BIT 8u
#define SPI_POLARITY_LOW 0u
#define SPI_POLARITY_HIGH 1u
#define SPI_PHASE_1EDGE 0u
#define SPI_PHASE_2EDGE 1u
#define SPI_NSS_SOFT 0u
#define SPI_BAUDRATEPRESCALER_2   2u
#define SPI_BAUDRATEPRESCALER_4   4u
#define SPI_BAUDRATEPRESCALER_8   8u
#define SPI_BAUDRATEPRESCALER_16  16u
#define SPI_BAUDRATEPRESCALER_32  32u
#define SPI_BAUDRATEPRESCALER_64  64u
#define SPI_BAUDRATEPRESCALER_128 128u
#define SPI_BAUDRATEPRESCALER_256 256u
#define SPI_FIRSTBIT_MSB 0u
#define SPI_FIRSTBIT_LSB 1u
typedef struct { uint32_t Mode, Direction, DataSize, CLKPolarity, CLKPhase, NSS, BaudRatePrescaler, FirstBit; } SPI_InitTypeDef;
typedef struct { SPI_TypeDef *Instance; SPI_InitTypeDef Init; volatile uint32_t ErrorCode; } SPI_HandleTypeDef;
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef *h);
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_SPI_Receive(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n, uint32_t timeout);

/* ---- ADC: polled single conversion ---- */
typedef ADC12_Regs ADC_TypeDef;
#define ADC1 ADC0
#define ADC_CHANNEL_0 0u    /* PA27 */
#define ADC_CHANNEL_1 1u    /* PA26 */
#define ADC_CHANNEL_2 2u    /* PA25 */
#define ADC_CHANNEL_3 3u    /* PA24 */
#define ADC_RESOLUTION_12B 12u
#define ADC_SAMPLETIME_DEFAULT 500u   /* ADC clocks; ST's names are cycles of a different clock */
typedef struct { uint32_t Resolution, ScanConvMode, ContinuousConvMode; } ADC_InitTypeDef;
typedef struct { uint32_t Channel, Rank, SamplingTime; } ADC_ChannelConfTypeDef;
typedef struct { ADC_TypeDef *Instance; ADC_InitTypeDef Init; volatile uint32_t ErrorCode; } ADC_HandleTypeDef;
HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c);
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t timeout);
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *h);
#define HAL_ADCEx_Calibration_Start(h, ...) HAL_OK   /* no calibration step on this ADC */

/* ---- TIM: PWM and time base ---- */
typedef GPTIMER_Regs TIM_TypeDef;
#define TIM1 TIMG7     /* PWM instance: CC0 on PA26, CC1 on PA27 */
#define TIM3 TIMG7
#define TIM6 TIMG0     /* time-base instance (interrupt on zero event) */
#define TIM_CHANNEL_1 0u
#define TIM_CHANNEL_2 4u
#define TIM_COUNTERMODE_UP 0u
#define TIM_OCMODE_PWM1 0x60u
#define TIM_OCPOLARITY_HIGH 0u
#define TIM_OCFAST_DISABLE 0u
typedef struct { uint32_t Prescaler, CounterMode, Period, ClockDivision, AutoReloadPreload; } TIM_Base_InitTypeDef;
typedef struct { uint32_t OCMode, Pulse, OCPolarity, OCFastMode; } TIM_OC_InitTypeDef;
typedef struct { TIM_TypeDef *Instance; TIM_Base_InitTypeDef Init; uint32_t fr_period; uint8_t fr_pwm; } TIM_HandleTypeDef;
HAL_StatusTypeDef HAL_TIM_Base_Init(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_Base_Stop(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_PWM_Init(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_PWM_ConfigChannel(TIM_HandleTypeDef *h, TIM_OC_InitTypeDef *oc, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *h, uint32_t ch);
void fr_tim_set_compare(TIM_HandleTypeDef *h, uint32_t ch, uint32_t pulse);
uint32_t fr_tim_get_compare(TIM_HandleTypeDef *h, uint32_t ch);
#define __HAL_TIM_SET_COMPARE(h, ch, v) fr_tim_set_compare((h), (ch), (v))
#define __HAL_TIM_GET_COMPARE(h, ch)    fr_tim_get_compare((h), (ch))
#define __HAL_TIM_GET_COUNTER(h)        DL_Timer_getTimerCount((h)->Instance)
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h);

/* ---- flash (main memory, 1 kB sectors, 64-bit programming with ECC) ---- */
#define FLASH_BASE 0x00000000u
#define FLASH_PAGE_SIZE 1024u          /* ST G0 is 2048, F4 sectors are 16 to 128 kB: use this macro, not a literal */
#define FLASH_TYPEERASE_PAGES 0u
#define FLASH_TYPEPROGRAM_DOUBLEWORD 3u
typedef struct { uint32_t TypeErase, Banks, Page, NbPages; } FLASH_EraseInitTypeDef;
HAL_StatusTypeDef HAL_FLASH_Unlock(void);
HAL_StatusTypeDef HAL_FLASH_Lock(void);
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *pageError);
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t addr, uint64_t data);
uint32_t HAL_FLASH_GetError(void);

/* ---- IWDG on the windowed watchdog, clocked from the 32.768 kHz low-frequency clock ---- */
typedef struct { uint32_t Prescaler, Reload, Window; } IWDG_InitTypeDef;
typedef struct { void *Instance; IWDG_InitTypeDef Init; } IWDG_HandleTypeDef;
#define IWDG 0
#define IWDG_PRESCALER_4   4u
#define IWDG_PRESCALER_8   8u
#define IWDG_PRESCALER_16  16u
#define IWDG_PRESCALER_32  32u
#define IWDG_PRESCALER_64  64u
#define IWDG_PRESCALER_128 128u
#define IWDG_PRESCALER_256 256u
#define IWDG_WINDOW_DISABLE 0xFFFu
HAL_StatusTypeDef HAL_IWDG_Init(IWDG_HandleTypeDef *h);
HAL_StatusTypeDef HAL_IWDG_Refresh(IWDG_HandleTypeDef *h);

void Error_Handler(void);  /* ST projects define this in main.c */

#ifdef __cplusplus
}
#endif
#endif

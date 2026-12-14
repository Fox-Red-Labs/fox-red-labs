/* STM32 HAL on TI Drivers (SimpleLink Low Power F3: CC2755P10, CC2340R5 and kin; the F2 chips share the driver names), on FreeRTOS as the SDK ships it.
 * Force-include this header (the forwarders in the build's fwd/ folder do it for ST's own header names) and link stm32_hal_tidrivers.c.
 * Names, enums and handle types follow ST's HAL so the code compiles; behavior follows the TI Drivers beneath: GPIO, UART2, SPI, I2C, ADC, PWM, Watchdog, NVS, AES, TRNG, Power and ClockP.
 * ST's peripheral and type names come from the MSPM0 layer's generated headers (stm32_hal_types.h, stm32_hal_names.h, stm32_ll_names.h), included by path.
 * Constants and prototypes are carried over from the MSPM0 header by gen_header.py. Instance names (USART1, SPI1, I2C1, ADC1, TIM2) are
 * entries of small tables; boards/<board>/st_tidrivers_map.h (written by gen_instances.py from the SysConfig output) says which TI Drivers instance each one is. */
#ifndef STM32_HAL_TIDRIVERS_H
#define STM32_HAL_TIDRIVERS_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <ti/devices/DeviceFamily.h>
#include <ti/drivers/GPIO.h>
#include <ti/drivers/UART2.h>
#include <ti/drivers/SPI.h>
#include <ti/drivers/I2C.h>
#include <ti/drivers/ADC.h>
#include <ti/drivers/PWM.h>
#include <ti/drivers/Watchdog.h>
#include <ti/drivers/NVS.h>
#include <ti/drivers/Power.h>
#include <ti/drivers/dpl/ClockP.h>
#include <ti/drivers/dpl/HwiP.h>
#include "ti_drivers_config.h"
#include "st_tidrivers_map.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FR_HAL_TIDRIVERS 1
#ifndef FR_CPUCLK_HZ
#define FR_CPUCLK_HZ 96000000u          /* CC27xx; the CC23xx runs at 48 MHz (FR_CPUCLK_HZ is set by the board's map header) */
#endif
#define FR_IRQ_NONE (-20)

typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;
typedef enum { HAL_UNLOCKED = 0, HAL_LOCKED = 1 } HAL_LockTypeDef;
typedef enum { RESET = 0, SET = 1 } FlagStatus, ITStatus;
typedef enum { DISABLE = 0, ENABLE = 1 } FunctionalState;
typedef enum { SUCCESS = 0, ERROR = 1 } ErrorStatus;
#include "stm32_hal_types.h"   /* generated: ST's *_InitTypeDef structures, one superset each */
#define HAL_MAX_DELAY 0xFFFFFFFFu
#define UNUSED(x) ((void)(x))
#define __HAL_LOCK(h)   do { (void)(h); } while (0)
#define __HAL_UNLOCK(h) do { (void)(h); } while (0)
#define __IO volatile
#ifndef __weak
#define __weak __attribute__((weak))
#endif

/* Peripheral instances. An ST instance name is the address of one entry of a small table, so ST's static initializers (.Instance = USART2) are constants.
   The entry's number is the ST number; stm32_hal_tidrivers.c maps it to a TI Drivers instance with the generated table. */
typedef struct { uint32_t n; } GPIO_TypeDef;
typedef struct { uint32_t n; } USART_TypeDef;
typedef struct { uint32_t n; } I2C_TypeDef;
typedef struct { uint32_t n; } SPI_TypeDef;
typedef struct { uint32_t n; } ADC_TypeDef;
typedef struct { uint32_t n; } TIM_TypeDef;
extern GPIO_TypeDef fr_gpio_inst[8];
extern USART_TypeDef fr_usart_inst[8];
extern I2C_TypeDef fr_i2c_inst[4];
extern SPI_TypeDef fr_spi_inst[4];
extern ADC_TypeDef fr_adc_inst[3];
extern TIM_TypeDef fr_tim_inst[18];
#define GPIOA (&fr_gpio_inst[0])
#define GPIOB (&fr_gpio_inst[1])
#define GPIOC (&fr_gpio_inst[2])
#define GPIOD (&fr_gpio_inst[3])
#define GPIOE (&fr_gpio_inst[4])
#define GPIOF (&fr_gpio_inst[5])
#define GPIOG (&fr_gpio_inst[6])
#define GPIOH (&fr_gpio_inst[7])
#define USART1  (&fr_usart_inst[1])
#define USART2  (&fr_usart_inst[2])
#define USART3  (&fr_usart_inst[3])
#define USART4  (&fr_usart_inst[4])
#define USART5  (&fr_usart_inst[5])
#define USART6  (&fr_usart_inst[6])
#define UART4   (&fr_usart_inst[4])
#define UART5   (&fr_usart_inst[5])
#define UART7   (&fr_usart_inst[7])
#define UART8   (&fr_usart_inst[0])
#define LPUART1 (&fr_usart_inst[1])
#define LPUART2 (&fr_usart_inst[2])
#define I2C1 (&fr_i2c_inst[1])
#define I2C2 (&fr_i2c_inst[2])
#define I2C3 (&fr_i2c_inst[3])
#define I2C4 (&fr_i2c_inst[0])
#define SPI1 (&fr_spi_inst[1])
#define SPI2 (&fr_spi_inst[2])
#define SPI3 (&fr_spi_inst[3])
#define SPI4 (&fr_spi_inst[0])
#define ADC1 (&fr_adc_inst[0])
#define ADC2 (&fr_adc_inst[1])
#define ADC3 (&fr_adc_inst[2])
#define TIM1  (&fr_tim_inst[1])
#define TIM2  (&fr_tim_inst[2])
#define TIM3  (&fr_tim_inst[3])
#define TIM4  (&fr_tim_inst[4])
#define TIM5  (&fr_tim_inst[5])
#define TIM6  (&fr_tim_inst[6])
#define TIM7  (&fr_tim_inst[7])
#define TIM8  (&fr_tim_inst[8])
#define TIM9  (&fr_tim_inst[9])
#define TIM10 (&fr_tim_inst[10])
#define TIM11 (&fr_tim_inst[11])
#define TIM12 (&fr_tim_inst[12])
#define TIM13 (&fr_tim_inst[13])
#define TIM14 (&fr_tim_inst[14])
#define TIM15 (&fr_tim_inst[15])
#define TIM16 (&fr_tim_inst[16])
#define TIM17 (&fr_tim_inst[17])
/* The MSPM0 layer's chip-independent sources and headers switch their MSPM0 parts off with this flag (the AM13 companion uses it too). */
#define FR_COMPANION_AM13 1
#ifndef FR_NOW_MS
#define FR_NOW_MS() HAL_GetTick()
#endif

/* ---- system and time ---- */
HAL_StatusTypeDef HAL_Init(void);
void HAL_IncTick(void);
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t ms);
void HAL_NVIC_SetPriority(int irq, uint32_t preempt, uint32_t sub);
void fr_nvic_enable(int irq);
void fr_nvic_disable(int irq);
#define HAL_NVIC_EnableIRQ(i)  fr_nvic_enable((int)(i))
#define HAL_NVIC_DisableIRQ(i) fr_nvic_disable((int)(i))
#define HAL_NVIC_SystemReset() NVIC_SystemReset()
/* ST interrupt names: accepted with no effect; the TI Drivers own the vectors and call the HAL callbacks */
#define ADC1_2_IRQn FR_IRQ_NONE
#define ADC1_COMP_IRQn FR_IRQ_NONE
#define ADC1_IRQn FR_IRQ_NONE
#define ADC_IRQn FR_IRQ_NONE
#define DMA1_Ch4_7_DMAMUX1_OVR_IRQn FR_IRQ_NONE
#define DMA1_Channel1_IRQn FR_IRQ_NONE
#define DMA1_Channel2_3_IRQn FR_IRQ_NONE
#define DMA1_Channel4_5_6_7_IRQn FR_IRQ_NONE
#define DMA1_Stream0_IRQn FR_IRQ_NONE
#define DMA1_Stream1_IRQn FR_IRQ_NONE
#define DMA1_Stream2_IRQn FR_IRQ_NONE
#define DMA1_Stream3_IRQn FR_IRQ_NONE
#define DMA1_Stream4_IRQn FR_IRQ_NONE
#define DMA1_Stream5_IRQn FR_IRQ_NONE
#define DMA1_Stream6_IRQn FR_IRQ_NONE
#define DMA1_Stream7_IRQn FR_IRQ_NONE
#define DMA2_Stream0_IRQn FR_IRQ_NONE
#define DMA2_Stream1_IRQn FR_IRQ_NONE
#define DMA2_Stream2_IRQn FR_IRQ_NONE
#define DMA2_Stream3_IRQn FR_IRQ_NONE
#define DMA2_Stream5_IRQn FR_IRQ_NONE
#define DMA2_Stream6_IRQn FR_IRQ_NONE
#define DMA2_Stream7_IRQn FR_IRQ_NONE
#define EXTI0_1_IRQn FR_IRQ_NONE
#define EXTI0_IRQn FR_IRQ_NONE
#define EXTI15_10_IRQn FR_IRQ_NONE
#define EXTI1_IRQn FR_IRQ_NONE
#define EXTI2_3_IRQn FR_IRQ_NONE
#define EXTI2_IRQn FR_IRQ_NONE
#define EXTI3_IRQn FR_IRQ_NONE
#define EXTI4_15_IRQn FR_IRQ_NONE
#define EXTI4_IRQn FR_IRQ_NONE
#define EXTI9_5_IRQn FR_IRQ_NONE
#define FLASH_IRQn FR_IRQ_NONE
#define FR_UART_IRQn FR_IRQ_NONE
#define I2C1_ER_IRQn FR_IRQ_NONE
#define I2C1_EV_IRQn FR_IRQ_NONE
#define I2C1_IRQn FR_IRQ_NONE
#define I2C2_3_IRQn FR_IRQ_NONE
#define I2C2_ER_IRQn FR_IRQ_NONE
#define I2C2_EV_IRQn FR_IRQ_NONE
#define I2C2_IRQn FR_IRQ_NONE
#define LPUART1_IRQn FR_IRQ_NONE
#define PVD_IRQn FR_IRQ_NONE
#define PVD_VDDIO2_IRQn FR_IRQ_NONE
#define RCC_CRS_IRQn FR_IRQ_NONE
#define RCC_IRQn FR_IRQ_NONE
#define RTC_Alarm_IRQn FR_IRQ_NONE
#define RTC_IRQn FR_IRQ_NONE
#define RTC_TAMP_IRQn FR_IRQ_NONE
#define RTC_WKUP_IRQn FR_IRQ_NONE
#define SPI1_IRQn FR_IRQ_NONE
#define SPI2_3_IRQn FR_IRQ_NONE
#define SPI2_IRQn FR_IRQ_NONE
#define TIM14_IRQn FR_IRQ_NONE
#define TIM15_IRQn FR_IRQ_NONE
#define TIM16_IRQn FR_IRQ_NONE
#define TIM17_IRQn FR_IRQ_NONE
#define TIM1_BRK_TIM9_IRQn FR_IRQ_NONE
#define TIM1_BRK_UP_TRG_COM_IRQn FR_IRQ_NONE
#define TIM1_CC_IRQn FR_IRQ_NONE
#define TIM1_TRG_COM_TIM11_IRQn FR_IRQ_NONE
#define TIM1_UP_TIM10_IRQn FR_IRQ_NONE
#define TIM1_UP_TIM16_IRQn FR_IRQ_NONE
#define TIM2_IRQn FR_IRQ_NONE
#define TIM3_IRQn FR_IRQ_NONE
#define TIM4_IRQn FR_IRQ_NONE
#define TIM5_IRQn FR_IRQ_NONE
#define TIM6_DAC_IRQn FR_IRQ_NONE
#define TIM6_DAC_LPTIM1_IRQn FR_IRQ_NONE
#define TIM6_IRQn FR_IRQ_NONE
#define TIM7_IRQn FR_IRQ_NONE
#define TIM7_LPTIM2_IRQn FR_IRQ_NONE
#define TIM8_BRK_TIM12_IRQn FR_IRQ_NONE
#define TIM8_CC_IRQn FR_IRQ_NONE
#define TIM8_TRG_COM_TIM14_IRQn FR_IRQ_NONE
#define TIM8_UP_TIM13_IRQn FR_IRQ_NONE
#define TIMG6_INT_IRQn FR_IRQ_NONE
#define TIMG7_INT_IRQn FR_IRQ_NONE
#define UART4_IRQn FR_IRQ_NONE
#define UART5_IRQn FR_IRQ_NONE
#define USART1_IRQn FR_IRQ_NONE
#define USART2_IRQn FR_IRQ_NONE
#define USART2_LPUART2_IRQn FR_IRQ_NONE
#define USART3_4_IRQn FR_IRQ_NONE
#define USART3_4_LPUART1_IRQn FR_IRQ_NONE
#define USART3_IRQn FR_IRQ_NONE
#define USART6_IRQn FR_IRQ_NONE
#define WWDG_IRQn FR_IRQ_NONE

/* ---- GPIO and EXTI ---- */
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

/* ---- UART ---- */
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
typedef struct __UART_HandleTypeDef {
  USART_TypeDef *Instance; UART_InitTypeDef Init;
  const uint8_t *pTxBuffPtr; uint16_t TxXferSize; volatile uint16_t TxXferCount;
  uint8_t *pRxBuffPtr; uint16_t RxXferSize; volatile uint16_t RxXferCount;
  volatile uint32_t ErrorCode; volatile uint32_t gState, RxState;
  uint8_t fr_dma_tx, fr_dma_rx;
  UART_AdvFeatureInitTypeDef AdvancedInit; uint32_t FifoMode; HAL_LockTypeDef Lock; uint32_t ReceptionType, RxEventType; uint16_t RxXferSizeUnused;
  struct __DMA_HandleTypeDef *hdmatx, *hdmarx;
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
void HAL_UART_MspInit(UART_HandleTypeDef *h);
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *h);
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h);
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h);
#define HAL_UART_GetState(h) ((h)->gState)

/* ---- I2C ---- */
#define I2C_MEMADD_SIZE_8BIT  1u
#define I2C_MEMADD_SIZE_16BIT 2u
#define I2C_ADDRESSINGMODE_7BIT 7u
#define I2C_DUTYCYCLE_2 0u
#define I2C_DUTYCYCLE_16_9 0x4000u
#define I2C_DUALADDRESS_DISABLE 0u
#define I2C_DUALADDRESS_ENABLE 1u
#define I2C_GENERALCALL_DISABLE 0u
#define I2C_GENERALCALL_ENABLE 1u
#define I2C_NOSTRETCH_DISABLE 0u
#define I2C_NOSTRETCH_ENABLE 1u
#define I2C_ADDRESSINGMODE_10BIT 10u
#define I2C_OA2_NOMASK 0u
#define I2C_FIRST_FRAME 1u
#define I2C_FIRST_AND_NEXT_FRAME 2u
#define I2C_NEXT_FRAME 4u
#define I2C_LAST_FRAME 8u
#define I2C_LAST_FRAME_NO_STOP 16u
#define I2C_FIRST_AND_LAST_FRAME 32u
#define HAL_I2C_STATE_READY 0x20u
#define HAL_I2C_STATE_BUSY 0x24u
#define HAL_I2C_ERROR_BERR 1u
#define HAL_I2C_ERROR_ARLO 2u
#define HAL_I2C_ERROR_TIMEOUT 0x20u
typedef struct __I2C_HandleTypeDef { I2C_TypeDef *Instance; I2C_InitTypeDef Init; uint8_t *pBuffPtr; uint16_t XferSize; volatile uint16_t XferCount;
  struct __DMA_HandleTypeDef *hdmatx, *hdmarx; volatile uint32_t State; volatile uint32_t ErrorCode; } I2C_HandleTypeDef;
HAL_StatusTypeDef HAL_I2C_Init(I2C_HandleTypeDef *h);
HAL_StatusTypeDef HAL_I2C_Master_Transmit(I2C_HandleTypeDef *h, uint16_t addr8, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_Master_Receive(I2C_HandleTypeDef *h, uint16_t addr8, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_Mem_Write(I2C_HandleTypeDef *h, uint16_t addr8, uint16_t mem, uint16_t memsz, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_Mem_Read(I2C_HandleTypeDef *h, uint16_t addr8, uint16_t mem, uint16_t memsz, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef *h, uint16_t addr8, uint32_t trials, uint32_t timeout);
HAL_StatusTypeDef HAL_I2C_DeInit(I2C_HandleTypeDef *h);
HAL_StatusTypeDef HAL_I2C_Master_Transmit_IT(I2C_HandleTypeDef *h, uint16_t addr8, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_I2C_Master_Receive_IT(I2C_HandleTypeDef *h, uint16_t addr8, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_I2C_Master_Transmit_DMA(I2C_HandleTypeDef *h, uint16_t addr8, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_I2C_Master_Receive_DMA(I2C_HandleTypeDef *h, uint16_t addr8, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_I2C_Mem_Write_IT(I2C_HandleTypeDef *h, uint16_t addr8, uint16_t mem, uint16_t memsz, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_I2C_Mem_Read_IT(I2C_HandleTypeDef *h, uint16_t addr8, uint16_t mem, uint16_t memsz, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_I2C_Mem_Write_DMA(I2C_HandleTypeDef *h, uint16_t addr8, uint16_t mem, uint16_t memsz, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_I2C_Mem_Read_DMA(I2C_HandleTypeDef *h, uint16_t addr8, uint16_t mem, uint16_t memsz, uint8_t *d, uint16_t n);
void HAL_I2C_MspInit(I2C_HandleTypeDef *h);
void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *h);
void HAL_I2C_MasterRxCpltCallback(I2C_HandleTypeDef *h);
void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *h);
void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *h);
void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *h);
void HAL_I2C_EV_IRQHandler(I2C_HandleTypeDef *h);
void HAL_I2C_ER_IRQHandler(I2C_HandleTypeDef *h);
#define HAL_I2C_GetState(h) ((h)->State)
#define HAL_I2C_GetError(h) ((h)->ErrorCode)

/* ---- SPI ---- */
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
#define SPI_MODE_SLAVE 0u
#define SPI_DIRECTION_2LINES_RXONLY 1u
#define SPI_DIRECTION_1LINE 2u
#define SPI_DATASIZE_16BIT 16u
#define SPI_NSS_HARD_INPUT 1u
#define SPI_NSS_HARD_OUTPUT 2u
#define SPI_TIMODE_DISABLE 0u
#define SPI_TIMODE_ENABLE 1u
#define SPI_CRCCALCULATION_DISABLE 0u
#define SPI_CRCCALCULATION_ENABLE 1u
#define SPI_NSS_PULSE_DISABLE 0u
#define SPI_NSS_PULSE_ENABLE 1u
#define SPI_CRC_LENGTH_DATASIZE 0u
#define SPI_BAUDRATEPRESCALER_FOUR_ 4u
#define HAL_SPI_STATE_READY 1u
#define HAL_SPI_STATE_BUSY 2u
typedef struct __SPI_HandleTypeDef { SPI_TypeDef *Instance; SPI_InitTypeDef Init; uint8_t *pTxBuffPtr; uint16_t TxXferSize; volatile uint16_t TxXferCount;
  uint8_t *pRxBuffPtr; uint16_t RxXferSize; volatile uint16_t RxXferCount; struct __DMA_HandleTypeDef *hdmatx, *hdmarx; volatile uint32_t State; volatile uint32_t ErrorCode; } SPI_HandleTypeDef;
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef *h);
HAL_StatusTypeDef HAL_SPI_DeInit(SPI_HandleTypeDef *h);
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_SPI_Receive(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n, uint32_t timeout);
/* _IT and _DMA forms run to completion inside the call and then call the callback, from the caller's context */
HAL_StatusTypeDef HAL_SPI_Transmit_IT(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_SPI_Receive_IT(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_SPI_TransmitReceive_IT(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n);
HAL_StatusTypeDef HAL_SPI_Transmit_DMA(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_SPI_Receive_DMA(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n);
HAL_StatusTypeDef HAL_SPI_TransmitReceive_DMA(SPI_HandleTypeDef *h, uint8_t *tx, uint8_t *rx, uint16_t n);
HAL_StatusTypeDef HAL_SPI_DMAPause(SPI_HandleTypeDef *h);
HAL_StatusTypeDef HAL_SPI_DMAResume(SPI_HandleTypeDef *h);
HAL_StatusTypeDef HAL_SPI_DMAStop(SPI_HandleTypeDef *h);
HAL_StatusTypeDef HAL_SPI_Abort(SPI_HandleTypeDef *h);
void HAL_SPI_IRQHandler(SPI_HandleTypeDef *h);
void HAL_SPI_MspInit(SPI_HandleTypeDef *h);
void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *h);
void HAL_SPI_RxCpltCallback(SPI_HandleTypeDef *h);
void HAL_SPI_TxRxCpltCallback(SPI_HandleTypeDef *h);
void HAL_SPI_TxHalfCpltCallback(SPI_HandleTypeDef *h);
void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *h);
#define HAL_SPI_GetState(h) ((h)->State)
#define HAL_SPI_GetError(h) ((h)->ErrorCode)

/* ---- ADC ---- */
#define ADC_RESOLUTION_12B 12u
#define ADC_RESOLUTION_10B 10u        /* the value is the number of bits (the LP-MSPM0G5187 converts at 12, 10 or 8 bits; 6 is refused) */
#define ADC_RESOLUTION_8B 8u
#define ADC_RESOLUTION_6B 6u
#define ADC_SAMPLETIME_DEFAULT 500u   /* ADC clocks; ST's names are cycles of a different clock */
#define ADC_REGULAR_RANK_1  1u
#define ADC_REGULAR_RANK_2  2u
#define ADC_REGULAR_RANK_3  3u
#define ADC_REGULAR_RANK_4  4u
#define ADC_REGULAR_RANK_5  5u
#define ADC_REGULAR_RANK_6  6u
#define ADC_REGULAR_RANK_7  7u
#define ADC_REGULAR_RANK_8  8u
#define ADC_RANK_CHANNEL_NUMBER 0x1000u
#define ADC_RANK_NONE 0x2000u
typedef struct { ADC_TypeDef *Instance; ADC_InitTypeDef Init; volatile uint32_t ErrorCode; volatile uint32_t State;
                 uint8_t fr_n, fr_next; uint16_t *fr_dst; uint32_t fr_dst_n; struct __DMA_HandleTypeDef *DMA_Handle; HAL_LockTypeDef Lock; } ADC_HandleTypeDef;
HAL_StatusTypeDef HAL_ADC_Init(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_DeInit(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_ConfigChannel(ADC_HandleTypeDef *h, ADC_ChannelConfTypeDef *c);
HAL_StatusTypeDef HAL_ADC_Start(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_Start_IT(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_Start_DMA(ADC_HandleTypeDef *h, uint32_t *buf, uint32_t n);
HAL_StatusTypeDef HAL_ADC_PollForConversion(ADC_HandleTypeDef *h, uint32_t timeout);
uint32_t HAL_ADC_GetValue(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_Stop(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_Stop_IT(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADC_Stop_DMA(ADC_HandleTypeDef *h);
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *h);
void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *h);
void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *h);
void HAL_ADC_MspInit(ADC_HandleTypeDef *h);
void HAL_ADC_IRQHandler(ADC_HandleTypeDef *h);
#define HAL_ADCEx_Calibration_Start(h, ...) HAL_OK   /* no calibration step on this ADC */
#define HAL_ADC_GetState(h) ((h)->State)
#define HAL_ADC_GetError(h) ((h)->ErrorCode)

/* ---- TIM ---- */
#define TIM_CHANNEL_1 0u
#define TIM_CHANNEL_2 4u
#define TIM_CHANNEL_3 8u
#define TIM_CHANNEL_4 12u
#define TIM_CHANNEL_ALL 0x3Cu
#define TIM_COUNTERMODE_UP 0u
#define TIM_COUNTERMODE_DOWN 0x10u
#define TIM_COUNTERMODE_CENTERALIGNED1 0x20u
#define TIM_COUNTERMODE_CENTERALIGNED2 0x40u
#define TIM_COUNTERMODE_CENTERALIGNED3 0x60u
#define TIM_CLOCKDIVISION_DIV1 0u
#define TIM_CLOCKDIVISION_DIV2 0x100u
#define TIM_CLOCKDIVISION_DIV4 0x200u
#define TIM_AUTORELOAD_PRELOAD_DISABLE 0u
#define TIM_AUTORELOAD_PRELOAD_ENABLE 0x80u
#define TIM_OCMODE_TIMING 0u
#define TIM_OCMODE_ACTIVE 0x10u
#define TIM_OCMODE_INACTIVE 0x20u
#define TIM_OCMODE_TOGGLE 0x30u
#define TIM_OCMODE_PWM1 0x60u
#define TIM_OCMODE_PWM2 0x70u
#define TIM_OCPOLARITY_HIGH 0u
#define TIM_OCPOLARITY_LOW 2u
#define TIM_OCNPOLARITY_HIGH 0u
#define TIM_OCNPOLARITY_LOW 8u
#define TIM_OCFAST_DISABLE 0u
#define TIM_OCFAST_ENABLE 4u
#define TIM_OCIDLESTATE_SET 0x100u
#define TIM_OCIDLESTATE_RESET 0u
#define TIM_OCNIDLESTATE_SET 0x200u
#define TIM_OCNIDLESTATE_RESET 0u
#define TIM_ICPOLARITY_RISING 0u
#define TIM_ICPOLARITY_FALLING 2u
#define TIM_ICPOLARITY_BOTHEDGE 0xAu
#define TIM_ICSELECTION_DIRECTTI 1u
#define TIM_ICSELECTION_INDIRECTTI 2u
#define TIM_ICSELECTION_TRC 3u
#define TIM_ICPSC_DIV1 0u
#define TIM_ICPSC_DIV2 4u
#define TIM_ICPSC_DIV4 8u
#define TIM_ICPSC_DIV8 12u
typedef enum { HAL_TIM_ACTIVE_CHANNEL_1 = 1, HAL_TIM_ACTIVE_CHANNEL_2 = 2, HAL_TIM_ACTIVE_CHANNEL_3 = 4, HAL_TIM_ACTIVE_CHANNEL_4 = 8, HAL_TIM_ACTIVE_CHANNEL_CLEARED = 0 } HAL_TIM_ActiveChannel;
typedef struct { TIM_TypeDef *Instance; TIM_Base_InitTypeDef Init; HAL_TIM_ActiveChannel Channel; volatile uint32_t State;
                 uint32_t fr_period; uint8_t fr_pwm; uint8_t fr_ic; uint8_t fr_ti_lsi; uint8_t fr_cap_n; uint16_t fr_cap[2]; struct __DMA_HandleTypeDef *hdma[7]; HAL_LockTypeDef Lock; } TIM_HandleTypeDef;
HAL_StatusTypeDef HAL_TIM_Base_Init(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_Base_DeInit(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_Base_Stop(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_PWM_Init(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_PWM_DeInit(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_PWM_ConfigChannel(TIM_HandleTypeDef *h, TIM_OC_InitTypeDef *oc, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_PWM_Start_IT(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_PWM_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_IC_Init(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_IC_ConfigChannel(TIM_HandleTypeDef *h, TIM_IC_InitTypeDef *ic, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_IC_Start(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_IC_Start_IT(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_IC_Stop(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_IC_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch);
uint32_t HAL_TIM_ReadCapturedValue(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_OC_Init(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_OC_ConfigChannel(TIM_HandleTypeDef *h, TIM_OC_InitTypeDef *oc, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_OC_Start_IT(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_OC_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch);
void HAL_TIM_IRQHandler(TIM_HandleTypeDef *h);
void fr_tim_set_compare(TIM_HandleTypeDef *h, uint32_t ch, uint32_t pulse);
uint32_t fr_tim_get_compare(TIM_HandleTypeDef *h, uint32_t ch);
uint32_t fr_tim_get_counter(TIM_HandleTypeDef *h);
void fr_tim_set_counter(TIM_HandleTypeDef *h, uint32_t v);
void fr_tim_set_autoreload(TIM_HandleTypeDef *h, uint32_t v);
void fr_tim_set_prescaler(TIM_HandleTypeDef *h, uint32_t v);
void fr_tim_enable_it(TIM_HandleTypeDef *h, uint32_t it, int on);
uint32_t fr_tim_get_flag(TIM_HandleTypeDef *h, uint32_t flag);
void fr_tim_clear_flag(TIM_HandleTypeDef *h, uint32_t flag);
#define TIM_FLAG_UPDATE 1u
#define TIM_FLAG_CC1 2u
#define TIM_FLAG_CC2 4u
#define TIM_FLAG_CC3 8u
#define TIM_FLAG_CC4 0x10u
#define TIM_IT_UPDATE 1u
#define TIM_IT_CC1 2u
#define TIM_IT_CC2 4u
#define TIM_IT_CC3 8u
#define TIM_IT_CC4 0x10u
#define __HAL_TIM_SET_COMPARE(h, ch, v) fr_tim_set_compare((h), (ch), (v))
#define __HAL_TIM_GET_COMPARE(h, ch)    fr_tim_get_compare((h), (ch))
#define __HAL_TIM_GET_COUNTER(h)        fr_tim_get_counter(h)
#define __HAL_TIM_SET_COUNTER(h, v)     fr_tim_set_counter((h), (v))
#define __HAL_TIM_SET_AUTORELOAD(h, v)  fr_tim_set_autoreload((h), (v))
#define __HAL_TIM_GET_AUTORELOAD(h)     ((h)->Init.Period)
#define __HAL_TIM_SET_PRESCALER(h, v)   fr_tim_set_prescaler((h), (v))
#define __HAL_TIM_ENABLE_IT(h, it)      fr_tim_enable_it((h), (it), 1)
#define __HAL_TIM_DISABLE_IT(h, it)     fr_tim_enable_it((h), (it), 0)
#define __HAL_TIM_GET_FLAG(h, f)        fr_tim_get_flag((h), (f))
#define __HAL_TIM_CLEAR_FLAG(h, f)      fr_tim_clear_flag((h), (f))
#define __HAL_TIM_CLEAR_IT(h, f)        fr_tim_clear_flag((h), (f))
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h);
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *h);
void HAL_TIM_OC_DelayElapsedCallback(TIM_HandleTypeDef *h);
void HAL_TIM_PWM_PulseFinishedCallback(TIM_HandleTypeDef *h);
void HAL_TIM_Base_MspInit(TIM_HandleTypeDef *h);
void HAL_TIM_PWM_MspInit(TIM_HandleTypeDef *h);
void HAL_TIM_IC_MspInit(TIM_HandleTypeDef *h);

/* ---- DMA ---- */
#define DMA_MEMORY_TO_MEMORY 0x80u
#define DMA_PERIPH_TO_MEMORY 0u
#define DMA_MEMORY_TO_PERIPH 0x40u
#define DMA_PINC_ENABLE 0x200u
#define DMA_PINC_DISABLE 0u
#define DMA_MINC_ENABLE 0x400u
#define DMA_MINC_DISABLE 0u
#define DMA_PDATAALIGN_BYTE 0u
#define DMA_PDATAALIGN_HALFWORD 0x800u
#define DMA_PDATAALIGN_WORD 0x1000u
#define DMA_MDATAALIGN_BYTE 0u
#define DMA_MDATAALIGN_HALFWORD 0x2000u
#define DMA_MDATAALIGN_WORD 0x4000u
#define DMA_NORMAL 0u
#define DMA_CIRCULAR 0x20u
#define DMA_PRIORITY_LOW 0u
#define DMA_PRIORITY_MEDIUM 0x1000u
#define DMA_PRIORITY_HIGH 0x2000u
#define DMA_PRIORITY_VERY_HIGH 0x3000u
#define HAL_DMA_FULL_TRANSFER 0u
#define HAL_DMA_HALF_TRANSFER 1u
typedef enum { HAL_DMA_STATE_RESET = 0, HAL_DMA_STATE_READY = 1, HAL_DMA_STATE_BUSY = 2, HAL_DMA_STATE_TIMEOUT = 3 } HAL_DMA_StateTypeDef;
typedef struct { uint32_t Channel, Request, Direction, PeriphInc, MemInc, PeriphDataAlignment, MemDataAlignment, Mode, Priority, FIFOMode, FIFOThreshold, MemBurst, PeriphBurst; } DMA_InitTypeDef;
typedef struct { uint32_t unused; } DMA_Channel_TypeDef;
typedef DMA_Channel_TypeDef DMA_Stream_TypeDef;
typedef struct __DMA_HandleTypeDef { DMA_Channel_TypeDef *Instance; DMA_InitTypeDef Init; HAL_LockTypeDef Lock; volatile HAL_DMA_StateTypeDef State; void *Parent;
  void (*XferCpltCallback)(struct __DMA_HandleTypeDef *); void (*XferHalfCpltCallback)(struct __DMA_HandleTypeDef *); void (*XferErrorCallback)(struct __DMA_HandleTypeDef *);
  void (*XferAbortCallback)(struct __DMA_HandleTypeDef *); volatile uint32_t ErrorCode; } DMA_HandleTypeDef;
#define DMA1_Channel1 ((DMA_Channel_TypeDef *)1)
#define DMA1_Channel2 ((DMA_Channel_TypeDef *)2)
#define DMA1_Channel3 ((DMA_Channel_TypeDef *)3)
#define DMA1_Channel4 ((DMA_Channel_TypeDef *)4)
#define DMA1_Channel5 ((DMA_Channel_TypeDef *)5)
#define DMA1_Stream0 ((DMA_Stream_TypeDef *)1)
#define DMA1_Stream1 ((DMA_Stream_TypeDef *)2)
#define DMA1_Stream2 ((DMA_Stream_TypeDef *)3)
#define DMA1_Stream3 ((DMA_Stream_TypeDef *)4)
#define DMA1_Stream4 ((DMA_Stream_TypeDef *)5)
#define DMA1_Stream5 ((DMA_Stream_TypeDef *)6)
#define DMA1_Stream6 ((DMA_Stream_TypeDef *)7)
#define DMA1_Stream7 ((DMA_Stream_TypeDef *)8)
#define DMA2_Stream0 ((DMA_Stream_TypeDef *)9)
#define DMA2_Stream1 ((DMA_Stream_TypeDef *)10)
#define DMA2_Stream2 ((DMA_Stream_TypeDef *)11)
#define DMA2_Stream3 ((DMA_Stream_TypeDef *)12)
#define DMA2_Stream4 ((DMA_Stream_TypeDef *)13)
#define DMA2_Stream5 ((DMA_Stream_TypeDef *)14)
#define DMA2_Stream6 ((DMA_Stream_TypeDef *)15)
#define DMA2_Stream7 ((DMA_Stream_TypeDef *)16)
HAL_StatusTypeDef HAL_DMA_Init(DMA_HandleTypeDef *h);
HAL_StatusTypeDef HAL_DMA_DeInit(DMA_HandleTypeDef *h);
HAL_StatusTypeDef HAL_DMA_Start(DMA_HandleTypeDef *h, uint32_t src, uint32_t dst, uint32_t len);
HAL_StatusTypeDef HAL_DMA_Start_IT(DMA_HandleTypeDef *h, uint32_t src, uint32_t dst, uint32_t len);
HAL_StatusTypeDef HAL_DMA_Abort(DMA_HandleTypeDef *h);
HAL_StatusTypeDef HAL_DMA_Abort_IT(DMA_HandleTypeDef *h);
HAL_StatusTypeDef HAL_DMA_PollForTransfer(DMA_HandleTypeDef *h, uint32_t level, uint32_t timeout);
void HAL_DMA_IRQHandler(DMA_HandleTypeDef *h);
uint32_t HAL_DMA_GetError(DMA_HandleTypeDef *h);
#define HAL_DMA_GetState(h) ((h)->State)

/* ---- flash and IWDG ---- */
#define FLASH_PAGE_SIZE 1024u          /* ST G0 is 2048, F4 sectors are 16 to 128 kB: use this macro, not a literal */
#define FLASH_TYPEERASE_PAGES 0u
#define FLASH_TYPEPROGRAM_DOUBLEWORD 3u
typedef struct { uint32_t TypeErase, Banks, Page, NbPages; } FLASH_EraseInitTypeDef;
HAL_StatusTypeDef HAL_FLASH_Unlock(void);
HAL_StatusTypeDef HAL_FLASH_Lock(void);
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *pageError);
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t addr, uint64_t data);
uint32_t HAL_FLASH_GetError(void);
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

/* ---- peripheral-specific pieces of this layer ---- */
#define __HAL_RCC_GPIOA_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define ADC_CHANNEL_0 0u
#define ADC_CHANNEL_1 1u
#define ADC_CHANNEL_2 2u
#define ADC_CHANNEL_3 3u
#define ADC_CHANNEL_4 4u
#define ADC_CHANNEL_5 5u
#define ADC_CHANNEL_6 6u
#define ADC_CHANNEL_7 7u
#define ADC_CHANNEL_TEMPSENSOR 16u   /* the chip's temperature through the Temperature driver, in ADC counts of ST's 12-bit scale at 3.3 V with ST's 0.76 V and 2.5 mV per degree */
#define ADC_CHANNEL_VREFINT 17u      /* 1.2 V expressed in counts of VDDS */
#define ADC_CHANNEL_VBAT 18u         /* VDDS / 3, the chip's battery channel (the ADC driver's internal signal) */
#define HAL_ADCEx_Calibration_Start(h, ...) HAL_OK   /* no calibration step on this ADC */
#define HAL_ADC_GetState(h) ((h)->State)
#define __HAL_SPI_ENABLE(h)  ((void)(h))
#define __HAL_SPI_DISABLE(h) ((void)(h))
#define __HAL_TIM_ENABLE(h)             ((void)HAL_TIM_Base_Start(h))
#define __HAL_TIM_DISABLE(h)            ((void)HAL_TIM_Base_Stop(h))
#define __HAL_DMA_GET_COUNTER(h)    0u
#define __HAL_GPIO_EXTI_GET_FLAG(p)       (fr_exti_pending & (p) ? 1u : 0u)
#define __HAL_GPIO_EXTI_GET_IT(p)         (fr_exti_pending & (p) ? 1u : 0u)
#define __HAL_GPIO_EXTI_CLEAR_FLAG(p)     (fr_exti_pending &= ~(uint32_t)(p))
#define __HAL_GPIO_EXTI_CLEAR_IT(p)       (fr_exti_pending &= ~(uint32_t)(p))
extern volatile uint32_t fr_exti_pending;

/* handle types of blocks the MSPM0 layer has none for: random number generator and AES */
#define RNG ((void *)0)
#define CRYP ((void *)0)
typedef struct { void *Instance; volatile uint32_t State; } RNG_HandleTypeDef;
#define CRYP_AES_ECB 0x0u
#define CRYP_AES_GCM_GMAC 0x1u
#define CRYP_KEYSIZE_128B 128u
#define CRYP_KEYSIZE_256B 256u
typedef struct { uint32_t DataType, KeySize; uint32_t *pKey; uint32_t *pInitVect; uint32_t Algorithm; uint32_t *Header; uint32_t HeaderSize; uint32_t IvSize; } CRYP_InitTypeDef;
typedef struct { void *Instance; CRYP_InitTypeDef Init; volatile uint32_t State; uint8_t fr_tag[16]; } CRYP_HandleTypeDef;
HAL_StatusTypeDef HAL_RNG_Init(RNG_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RNG_DeInit(RNG_HandleTypeDef *h);
HAL_StatusTypeDef HAL_RNG_GenerateRandomNumber(RNG_HandleTypeDef *h, uint32_t *r);
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef *h);
HAL_StatusTypeDef HAL_CRYP_Init(CRYP_HandleTypeDef *h);
HAL_StatusTypeDef HAL_CRYP_DeInit(CRYP_HandleTypeDef *h);
HAL_StatusTypeDef HAL_CRYP_Encrypt(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYP_Decrypt(CRYP_HandleTypeDef *h, uint32_t *in, uint16_t size, uint32_t *out, uint32_t timeout);
HAL_StatusTypeDef HAL_CRYPEx_AESGCM_GenerateAuthTAG(CRYP_HandleTypeDef *h, uint32_t *tag, uint32_t timeout);
#define HAL_I2C_ERROR_NONE 0u
#define HAL_I2C_ERROR_AF 4u
uint32_t fr_flash_base(void);
void fr_yield(void);
void fr_uart_close(UART_HandleTypeDef *h);
uint32_t fr_standby_count(int start);
int fr_temp_c(void);
int fr_temp_raw_q(void);
void fr_pwm_regs(uint32_t *tgt, uint32_t *cc);
void fr_exti_arm(int dio, unsigned bit);
int fr_dio(const GPIO_TypeDef *p, unsigned bit);
#undef FLASH_PAGE_SIZE
#define FLASH_PAGE_SIZE 2048u          /* the chip's flash sector; ST G0 is 2048, F4 sectors are 16 to 128 kB: use this macro, not a literal */
#define FLASH_TYPEPROGRAM_WORD 2u
#define FLASH_TYPEPROGRAM_HALFWORD 1u

/* ST's Nucleo examples call these directly; the GPIO block needs no clock enable here (guarded: the MSPM0 header defines the same names in newer revisions) */
#ifndef LED4_GPIO_CLK_ENABLE
#define LED1_GPIO_CLK_ENABLE() ((void)0)
#define LED2_GPIO_CLK_ENABLE() ((void)0)
#define LED3_GPIO_CLK_ENABLE() ((void)0)
#define LED4_GPIO_CLK_ENABLE() ((void)0)
#define LED1_GPIO_CLK_DISABLE() ((void)0)
#define LED2_GPIO_CLK_DISABLE() ((void)0)
#define LED3_GPIO_CLK_DISABLE() ((void)0)
#define LED4_GPIO_CLK_DISABLE() ((void)0)
#endif
#include "stm32_hal_compat.h"
#include "stm32_ll_mspm0.h"
#include "stm32_ll_names.h"   /* generated: the LL_ names this layer does not implement */
#include "stm32_hal_names.h"  /* last: every name the layer did not define itself, accepted with no effect */

#ifdef __cplusplus
}
#endif
#endif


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
#ifdef __MSPM33C321A__
#include "stm32_hal_mspm33.h"   /* the Cortex-M33 chip: core, interrupt names and the instance map (stm32_hal_mspm33.inc has the code) */
#else
#include <ti/driverlib/m0p/dl_core.h>
#ifdef FR_SMALL
#include "fr_small.h"   /* the LP-MSPM0L1306 and LP-MSPM0C1104: missing timers and port B aliased */
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define FR_HAL_MSPM0 1
#ifdef __MSPM0L2228__
/* the MSPM0L2228 has TIMG0, TIMG4, TIMG5, TIMG8, TIMG12 and TIMA0: ST's TIM2/TIM5 take TIMG8, TIM1/TIM3 take TIMG4 (TIMG0 stays TIM6, TIMG5 is the layer's low-power timer) */
#define TIMG6 TIMG8
#define TIMG6_BASE TIMG8_BASE
#define TIMG6_INT_IRQn TIMG8_INT_IRQn
#define TIMG6_IRQHandler TIMG8_IRQHandler
#define TIMG7 TIMG4
#define TIMG7_BASE TIMG4_BASE
#define TIMG7_INT_IRQn TIMG4_INT_IRQn
#define TIMG7_IRQHandler TIMG4_IRQHandler
#define WWDT1 WWDT0   /* the one window watchdog the chip has behind ST's WWDG */
#define FR_UART_TX_PINCM IOMUX_PINCM25
#define FR_UART_RX_PINCM IOMUX_PINCM26
#define FR_UART_TX_FUNC IOMUX_PINCM25_PF_UART0_TX
#define FR_UART_RX_FUNC IOMUX_PINCM26_PF_UART0_RX
/* the same GPIO pins as the LP-MSPM0G3507 layout (SPI1: PB9 SCLK, PB8 PICO, PB7 POCI), their PINCM numbers on this chip */
#define FR_SPI_SCLK_PINCM IOMUX_PINCM30
#define FR_SPI_SCLK_FUNC IOMUX_PINCM30_PF_SPI1_SCLK
#define FR_SPI_PICO_PINCM IOMUX_PINCM29
#define FR_SPI_PICO_FUNC IOMUX_PINCM29_PF_SPI1_PICO
#define FR_SPI_POCI_PINCM IOMUX_PINCM28
#define FR_SPI_POCI_FUNC IOMUX_PINCM28_PF_SPI1_POCI
#endif
/* FR_CPUCLK_HZ is the CPU clock as it runs now (a variable, see stm32_hal_rcc.h); the chip's own clock is read at HAL_Init and ST's clock calls move it */

typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;
typedef enum { HAL_UNLOCKED = 0, HAL_LOCKED = 1 } HAL_LockTypeDef;
typedef enum { RESET = 0, SET = 1 } FlagStatus, ITStatus;
typedef enum { DISABLE = 0, ENABLE = 1 } FunctionalState;
typedef enum { SUCCESS = 0, ERROR = 1 } ErrorStatus;
#include "stm32_hal_types.h"   /* generated: ST's *_InitTypeDef structures, one superset each */
#include "stm32_hal_regs.h"    /* register access through an instance: USART_TypeDef and I2C_TypeDef lie over the chip's registers */
#define HAL_MAX_DELAY 0xFFFFFFFFu
#define UNUSED(x) ((void)(x))
#define __HAL_LOCK(h)   do { (void)(h); } while (0)
#define __HAL_UNLOCK(h) do { (void)(h); } while (0)
#define __IO volatile
#define __weak __attribute__((weak))
/* A block keeps no register write until some cycles after its power enable: 4 ULPCLK on MSPM0 (8 CPU cycles at 80/40 MHz), 6 on MSPM33 (24 at 160/40). A write made too soon
 * is lost with no fault (docs/research/forum-queue/evidence/2026-12-31-mspm0-pwren-wait/how.md). Every power enable in the layer is followed by delay_cycles(FR_PWREN_CYCLES) or longer. */
#ifdef __MSPM33C321A__
#define FR_PWREN_CYCLES 24u
#else
#define FR_PWREN_CYCLES 16u
#endif
#define __HAL_RCC_GPIOA_CLK_ENABLE() do { DL_GPIO_enablePower(GPIOA); delay_cycles(FR_PWREN_CYCLES); } while (0)
#ifdef FR_SMALL
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#else
#define __HAL_RCC_GPIOB_CLK_ENABLE() do { DL_GPIO_enablePower(GPIOB); delay_cycles(FR_PWREN_CYCLES); } while (0)
#endif


/* ---- system and time ---- */
HAL_StatusTypeDef HAL_Init(void);
void HAL_IncTick(void);
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t ms);
void HAL_NVIC_SetPriority(IRQn_Type irq, uint32_t preempt, uint32_t sub);
#define FR_IRQ_NONE ((IRQn_Type)-20)   /* ST interrupt of a peripheral this layer does not route */
void fr_nvic_enable(int irq);
void fr_nvic_disable(int irq);
#define HAL_NVIC_EnableIRQ(i)  fr_nvic_enable((int)(i))
#define HAL_NVIC_DisableIRQ(i) fr_nvic_disable((int)(i))
#define HAL_NVIC_SystemReset() NVIC_SystemReset()
#ifdef __MSPM33C321A__
#include "stm32_hal_mspm33_irq.h"   /* interrupt names on the Cortex-M33 chip: one vector per timer and per GPIO port */
#else
/* EXTI vectors: every GPIO interrupt on this chip arrives in one GROUP1 vector */
#define EXTI0_IRQn      GPIOA_INT_IRQn
#define EXTI0_1_IRQn    GPIOA_INT_IRQn
#define EXTI2_3_IRQn    GPIOA_INT_IRQn
#define EXTI4_15_IRQn   GPIOA_INT_IRQn
#define EXTI9_5_IRQn    GPIOA_INT_IRQn
#define EXTI15_10_IRQn  GPIOA_INT_IRQn

/* interrupt names ST's code enables: each lands on the chip interrupt the layer's handler owns, or on FR_IRQ_NONE */
#ifdef __MSPM33C321A__
#define FR_UART_IRQn UC12_INT_IRQn
#elif defined(__MSPM0G5187__)
#define FR_UART_IRQn UC0_INT_IRQn
#else
#define FR_UART_IRQn UART0_INT_IRQn
#endif
#define USART1_IRQn FR_UART_IRQn
#define USART2_IRQn FR_UART_IRQn
#define USART2_LPUART2_IRQn FR_UART_IRQn
#define USART3_4_IRQn FR_IRQ_NONE
#define USART3_4_LPUART1_IRQn FR_UART_IRQn
#define USART3_IRQn FR_IRQ_NONE
#define USART6_IRQn FR_IRQ_NONE
#define UART4_IRQn FR_IRQ_NONE
#define UART5_IRQn FR_IRQ_NONE
#define LPUART1_IRQn FR_UART_IRQn
#define TIM2_IRQn TIMG6_INT_IRQn
#define TIM3_IRQn TIMG7_INT_IRQn
#define TIM4_IRQn TIMA0_INT_IRQn
#define TIM5_IRQn TIMG6_INT_IRQn
#define TIM6_IRQn TIMG0_INT_IRQn
#define TIM7_IRQn TIMG0_INT_IRQn
#define TIM6_DAC_IRQn TIMG0_INT_IRQn
#define TIM6_DAC_LPTIM1_IRQn TIMG0_INT_IRQn
#define TIM7_LPTIM2_IRQn TIMG0_INT_IRQn
#define TIM14_IRQn TIMG0_INT_IRQn
#define TIM16_IRQn TIMG0_INT_IRQn
#define TIM17_IRQn TIMG0_INT_IRQn
#define TIM1_BRK_UP_TRG_COM_IRQn TIMG7_INT_IRQn
#define TIM1_CC_IRQn TIMG7_INT_IRQn
#define TIM1_UP_TIM10_IRQn TIMG7_INT_IRQn
#define TIM1_BRK_TIM9_IRQn TIMG7_INT_IRQn
#define TIM1_TRG_COM_TIM11_IRQn TIMG7_INT_IRQn
#define TIM8_UP_TIM13_IRQn TIMA0_INT_IRQn
#define TIM8_CC_IRQn TIMA0_INT_IRQn
#define TIM1_UP_TIM16_IRQn TIMG7_INT_IRQn
#define TIM15_IRQn TIMG6_INT_IRQn
#define TIM8_BRK_TIM12_IRQn TIMA0_INT_IRQn
#define TIM8_TRG_COM_TIM14_IRQn TIMA0_INT_IRQn
#define DMA1_Channel1_IRQn DMA_INT_IRQn
#define DMA1_Channel2_3_IRQn DMA_INT_IRQn
#define DMA1_Ch4_7_DMAMUX1_OVR_IRQn DMA_INT_IRQn
#define DMA1_Channel4_5_6_7_IRQn DMA_INT_IRQn
#define DMA1_Stream0_IRQn DMA_INT_IRQn
#define DMA1_Stream1_IRQn DMA_INT_IRQn
#define DMA1_Stream2_IRQn DMA_INT_IRQn
#define DMA1_Stream3_IRQn DMA_INT_IRQn
#define DMA1_Stream4_IRQn DMA_INT_IRQn
#define DMA1_Stream5_IRQn DMA_INT_IRQn
#define DMA1_Stream6_IRQn DMA_INT_IRQn
#define DMA1_Stream7_IRQn DMA_INT_IRQn
#define DMA2_Stream0_IRQn DMA_INT_IRQn
#define DMA2_Stream1_IRQn DMA_INT_IRQn
#define DMA2_Stream2_IRQn DMA_INT_IRQn
#define DMA2_Stream3_IRQn DMA_INT_IRQn
#define DMA2_Stream5_IRQn DMA_INT_IRQn
#define DMA2_Stream6_IRQn DMA_INT_IRQn
#define DMA2_Stream7_IRQn DMA_INT_IRQn
#define ADC1_IRQn ADC0_INT_IRQn
#define ADC_IRQn ADC0_INT_IRQn
#define ADC1_COMP_IRQn ADC0_INT_IRQn
#define ADC1_2_IRQn ADC0_INT_IRQn
#define I2C1_IRQn FR_IRQ_NONE
#define I2C1_EV_IRQn FR_IRQ_NONE
#define I2C1_ER_IRQn FR_IRQ_NONE
#define I2C2_IRQn FR_IRQ_NONE
#define I2C2_EV_IRQn FR_IRQ_NONE
#define I2C2_ER_IRQn FR_IRQ_NONE
#define I2C2_3_IRQn FR_IRQ_NONE
#define SPI1_IRQn FR_IRQ_NONE
#define SPI2_IRQn FR_IRQ_NONE
#define SPI2_3_IRQn FR_IRQ_NONE
#define RTC_IRQn FR_IRQ_NONE
#define RTC_TAMP_IRQn FR_IRQ_NONE
#define RTC_Alarm_IRQn FR_IRQ_NONE
#define RTC_WKUP_IRQn FR_IRQ_NONE
#define FLASH_IRQn FR_IRQ_NONE
#define RCC_IRQn FR_IRQ_NONE
#define RCC_CRS_IRQn FR_IRQ_NONE
#define PVD_IRQn FR_IRQ_NONE
#define PVD_VDDIO2_IRQn FR_IRQ_NONE
#define WWDG_IRQn FR_IRQ_NONE
#define EXTI1_IRQn GPIOA_INT_IRQn
#define EXTI2_IRQn GPIOA_INT_IRQn
#define EXTI3_IRQn GPIOA_INT_IRQn
#define EXTI4_IRQn GPIOA_INT_IRQn

#endif

/* ---- GPIO and EXTI ---- */
typedef GPIO_Regs GPIO_TypeDef;
#if !defined(GPIOC) && !defined(__MSPM33C321A__) && !defined(FR_SDK_CONFIG_TU)   /* FR_SDK_CONFIG_TU: build.sh sets it for SysConfig's ti_msp_dl_config.c, which must see the SDK's own GPIOC, not a null or a pin-map marker */
#define GPIOC ((GPIO_TypeDef *)0)   /* no port C on this chip: the GPIO calls ignore a null port (the MSPM33 has it) */
#endif
#ifndef GPIOD
#define GPIOD ((GPIO_TypeDef *)0)
#endif
#ifndef GPIOE
#define GPIOE ((GPIO_TypeDef *)0)
#endif
#ifndef GPIOF
#define GPIOF ((GPIO_TypeDef *)0)
#endif
#ifndef GPIOG
#define GPIOG ((GPIO_TypeDef *)0)
#endif
#ifndef GPIOH
#define GPIOH ((GPIO_TypeDef *)0)
#endif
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

/* ST's SPIx->CR1. The chip has no such register, so the field has a type of its own and no storage that is ever read or written:
   MODIFY_REG(hspi.Instance->CR1, SPI_BAUDRATEPRESCALER_256, SPI_BAUDRATEPRESCALER_n), the line SD-card drivers use to change speed, reaches
   fr_spi_cr1_modify (stm32_hal_compat.h, REGISTERS.md). Any other use of CR1 stops at the compiler. */
typedef struct { uint32_t fr_use_MODIFY_REG_with_a_prescaler; } fr_spi_cr1_t;
void fr_spi_cr1_modify(const void *cr1, uint32_t clear, uint32_t set);
/* ---- UART: blocking, interrupt, DMA ---- */
#ifdef __MSPM33C321A__
/* UNICOMM chip: ST's USART1, USART2 and LPUART1 are UC12 on PA10 TX and PA11 RX (the LaunchPad kit's backchannel); USART3 and up are UC13_0 (pins not routed).
   DriverLib's calls take the UNICOMM_Inst_Regs handle (UC12); the registers are read from the UART block. */
#define FR_UART0  ((USART_TypeDef *)UC12_UART_BASE)
#define FR_UART1  ((USART_TypeDef *)UC13_0_UART_BASE)
#define FR_DLUART(i) ((USART_TypeDef *)(i) == FR_UART0 ? UC12 : UC13_0)
#define FR_HAS_I2C 0
#define FR_HAS_SPI 0
typedef struct { uint32_t unused; } I2C_TypeDef;
typedef struct { uint32_t unused; } SPI_TypeDef;
#define I2C1 ((I2C_TypeDef *)0)
#define I2C2 I2C1
#define I2C3 I2C1
#define I2C4 I2C1
#define SPI1 ((SPI_TypeDef *)UC2_BASE)   /* ST's SPI1 to SPI4 are UC2 (stm32_hal_mspm33.inc) */
#define SPI2 SPI1
#define SPI3 SPI1
#define SPI4 SPI1
#elif defined(__MSPM0G5187__)
/* UNICOMM chip: the UART on UC0 is routed to PA10 TX and PA11 RX; DriverLib's calls take UC0, the registers are read from the UART block */
#define FR_UART0  ((USART_TypeDef *)UC_UART_BASE(UC0_BASE))
#define FR_UART1  ((USART_TypeDef *)UC_UART_BASE(UC1_BASE))
#define FR_DLUART(i) ((USART_TypeDef *)(i) == FR_UART0 ? UC0 : UC1)
/* I2C and SPI live in the UNICOMM blocks too: ST's I2C1 to I2C3 are UC1 (PA8 SDA, PA9 SCL: BoosterPack pins 10 and 9),
   ST's SPI1 to SPI4 are UC3 (PB9 SCLK, PB8 PICO, PB7 POCI, the same pins as ST-on-G3507). UC0 stays the backchannel UART.
   The handles hold the block's base address; stm32_hal_unicomm.inc maps it to DriverLib's UC1 and UC3. */
#define FR_HAS_I2C 1
#define FR_HAS_SPI 1
#define FR_DLSPI(i) ((void)(i), UC3)    /* DriverLib's handle for an ST SPI instance */
#define FR_SPI_CR1 1
typedef struct { uint32_t unused; } I2C_TypeDef;
typedef struct { uint32_t unused; fr_spi_cr1_t CR1; } SPI_TypeDef;
#define I2C1 ((I2C_TypeDef *)UC1_BASE)
#define I2C2 I2C1
#define I2C3 I2C1
#define I2C4 I2C1
#define SPI1 ((SPI_TypeDef *)UC3_BASE)
#define SPI2 SPI1
#define SPI3 SPI1
#define SPI4 SPI1
#else
#define FR_UART0  ((USART_TypeDef *)UART0_BASE)
#ifdef FR_BOARD_C1104
#define FR_UART1  FR_UART0           /* no second UART on the C1104 */
#else
#define FR_UART1  ((USART_TypeDef *)UART1_BASE)
#endif
#define FR_DLUART(i) ((UART_Regs *)(i))
#ifdef FR_SMALL
#define FR_HAS_I2C 0                 /* not routed on the small boards (PERIPHERALS-mspm0l1306.md) */
#define FR_HAS_SPI 0
#else
#define FR_HAS_I2C 1
#define FR_HAS_SPI 1
#endif
#define FR_DLSPI(i) ((SPI_Regs *)(i))
#endif
/* UART0 is the LaunchPad kit's backchannel (PA10 TX, PA11 RX). ST's USART1 and USART2 both land on it, because ST's boards put the
   virtual COM port on either; the other USARTs map to a second chip UART whose pins the layer does not route. */
#define USART1  FR_UART0
#define USART2  FR_UART0
#define LPUART1 FR_UART0
#define LPUART2 FR_UART0
#define USART3  FR_UART1
#define USART4  FR_UART1
#define USART5  FR_UART1
#define USART6  FR_UART1
#define UART4   FR_UART1
#define UART5   FR_UART1
#define UART7   FR_UART1
#define UART8   FR_UART1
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
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *h, uint16_t n);
/* A receive that filled its buffer: ST's ReceiveToIdle_IT and _DMA call HAL_UARTEx_RxEventCallback (once, with the size) and not RxCpltCallback. The chip's idle event is not used (stm32_hal_extra.c). */
static inline void fr_uart_rx_done(UART_HandleTypeDef *h) { if (h->ReceptionType) { h->ReceptionType = 0; HAL_UARTEx_RxEventCallback(h, h->RxXferSize); } else HAL_UART_RxCpltCallback(h); }
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h);
#define HAL_UART_GetState(h) ((h)->gState)

/* ---- I2C: blocking controller ---- */
#if defined(FR_SMALL)
typedef struct { uint32_t unused; } I2C_TypeDef;   /* I2C and SPI are not routed on the small boards: Init returns HAL_ERROR (stm32_hal_small.inc) */
#define I2C1 ((I2C_TypeDef *)0)
#define I2C2 I2C1
#define I2C3 I2C1
#define I2C4 I2C1
#elif FR_HAS_I2C && !defined(__MSPM0G5187__)
#undef I2C1
#define I2C1 ((I2C_TypeDef *)I2C1_BASE)
#define I2C2 I2C1
#define I2C3 I2C1
#define I2C4 I2C1
#endif
/* I2C1, SPI1 and ADC0 are already DriverLib's own names; I2C1 is the instance wired to PB2 (SCL) and PB3 (SDA) */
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
#define HAL_I2C_ERROR_AF 4u            /* ST's value: the acknowledge failure a NACK sets (stm32_hal_names.h would otherwise give the name a made-up number) */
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

/* ---- SPI: blocking controller ---- */
#if defined(FR_SMALL)
typedef struct { uint32_t unused; } SPI_TypeDef;
#define SPI1 ((SPI_TypeDef *)0)
#define SPI2 SPI1
#define SPI3 SPI1
#define SPI4 SPI1
#elif FR_HAS_SPI && !defined(__MSPM0G5187__)
#define FR_SPI_CR1 1
typedef union { SPI_Regs r; struct { uint8_t fr_pad[sizeof(SPI_Regs)]; fr_spi_cr1_t CR1; }; } SPI_TypeDef;   /* the chip's SPI registers, and ST's CR1 name past their end */
#undef SPI1
#define SPI1 ((SPI_TypeDef *)SPI1_BASE)
#define SPI2 SPI1
#define SPI3 SPI1
#define SPI4 SPI1
#endif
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
#define __HAL_SPI_ENABLE(h)  DL_SPI_enable((h)->Instance)
#define __HAL_SPI_DISABLE(h) DL_SPI_disable((h)->Instance)

/* ---- ADC: polled, interrupt, scan sequences ---- */
#ifdef __MSPM33C321A__
typedef HSADC_ADC_LITE_REGS_Regs ADC_TypeDef;   /* the high-speed ADC; ST's ADC calls return HAL_ERROR here (builds only, stm32_hal_mspm33.inc) */
#define ADC1 ((ADC_TypeDef *)ADC0_ADC_LITE_REGS_BASE)
#define ADC2 ((ADC_TypeDef *)ADC1_ADC_LITE_REGS_BASE)
#define ADC3 ADC2
#else
typedef ADC12_Regs ADC_TypeDef;
#define ADC1 ((ADC_TypeDef *)ADC0_BASE)
#define ADC2 ADC1
#define ADC3 ADC1
#endif
#ifdef __MSPM33C321A__
#define ADC_CHANNEL_0 0u
#define ADC_CHANNEL_1 1u
#define ADC_CHANNEL_2 2u
#define ADC_CHANNEL_3 3u
#elif defined(__MSPM0G5187__)
/* ST channel n is the n-th chip ADC input that reaches a header pin (the table is in stm32_hal_mspm0.c, adc_map): 0 J1 pin 2 (PA25), 1 J1 pin 8 (PB25),
   2 J2 pin 18 (PB24), 3 J2 pin 11 (PA22), 4 J2 pin 14 (PB19), 5 J1 pin 7 (PB18), 6 J2 pin 15 (PB17), 7 J3 pin 26 (PA16), 8 J3 pin 27 (PA15),
   9 J3 pin 30 (PA14), 10 J3 pin 29 (PA13), 11 J3 pin 28 (PA12) */
#define ADC_CHANNEL_0 0u
#define ADC_CHANNEL_1 1u
#define ADC_CHANNEL_2 2u
#define ADC_CHANNEL_3 3u
#define ADC_CHANNEL_4 4u
#define ADC_CHANNEL_5 5u
#define ADC_CHANNEL_6 6u
#define ADC_CHANNEL_7 7u
#define ADC_CHANNEL_8 8u
#define ADC_CHANNEL_9 9u
#define ADC_CHANNEL_10 10u
#define ADC_CHANNEL_11 11u
#else
#define ADC_CHANNEL_0 0u    /* PA27 */
#define ADC_CHANNEL_1 1u    /* PA26 */
#define ADC_CHANNEL_2 2u    /* PA25 */
#define ADC_CHANNEL_3 3u    /* PA24 */
#ifdef __MSPM0G3519__
#define ADC_CHANNEL_4 4u    /* the pad the DAC drives (PA15, chip ADC1 channel 0): ST's examples read their DAC through this channel */
#endif
#endif
#define ADC_CHANNEL_TEMPSENSOR 16u   /* the chip's temperature sensor: ADC channel FR_ADC_TEMP_CH */
#define ADC_CHANNEL_VBAT 18u         /* not on this chip: ConfigChannel returns HAL_ERROR */
#define ADC_CHANNEL_VREFINT 17u      /* not on this chip: ConfigChannel returns HAL_ERROR */
#ifndef FR_ADC_TEMP_CH
#ifdef __MSPM33C321A__
#define FR_ADC_TEMP_CH 0u
#elif defined(__MSPM0G5187__)
#define FR_ADC_TEMP_CH 29u      /* SysConfig's device data names channel 29; read 828 (0.67 V) steady on this board */
#elif defined(__MSPM0L2228__)
#define FR_ADC_TEMP_CH 29u      /* SysConfig's device data for the MSPM0L222x names ADC channel 29 (32 analog channels) */
#else
#define FR_ADC_TEMP_CH 11u
#endif
#endif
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
/* injected conversions (stm32_hal_inj.inc): a group of up to four ranks on its own trigger; the LP-MSPM0G5187 and the MSPM33 return HAL_ERROR from the config call */
HAL_StatusTypeDef HAL_ADCEx_InjectedConfigChannel(ADC_HandleTypeDef *h, ADC_InjectionConfTypeDef *c);
HAL_StatusTypeDef HAL_ADCEx_InjectedStart(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADCEx_InjectedStart_IT(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADCEx_InjectedStop(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADCEx_InjectedStop_IT(ADC_HandleTypeDef *h);
HAL_StatusTypeDef HAL_ADCEx_InjectedPollForConversion(ADC_HandleTypeDef *h, uint32_t timeout);
uint32_t HAL_ADCEx_InjectedGetValue(ADC_HandleTypeDef *h, uint32_t rank);
void HAL_ADCEx_InjectedConvCpltCallback(ADC_HandleTypeDef *h);
#define HAL_ADCEx_Calibration_Start(h, ...) HAL_OK   /* no calibration step on this ADC */
/* CubeMX writes this into every G4 and L4 project with an ADC. Each ADC here converts on its own, which is ST's independent mode; a dual mode is refused. */
#define HAL_ADCEx_MultiModeConfigChannel(h, m) ((void)(h), ((m) != 0 && (m)->Mode == ADC_MODE_INDEPENDENT) ? HAL_OK : HAL_ERROR)
#define HAL_ADC_GetState(h) ((h)->State)
#define HAL_ADC_GetError(h) ((h)->ErrorCode)

/* ---- TIM: time base, PWM, input capture ---- */
typedef GPTIMER_Regs TIM_TypeDef;
/* ST's TIM1..TIM24 share the chip's timers: TIMG7 has two compare channels (CC0 on PA26, CC1 on PA27 on the LP-MSPM0G3507),
   TIMA0 four, TIMG0 and TIMG6 none that the layer routes. Two ST timers that map to one chip timer cannot both be used. */
#ifdef __MSPM33C321A__
/* every ST timer has its own chip timer here (the MSPM0 shares two or three): TIM1 TIMA0_0, TIM8 TIMA0_1, TIM2 and TIM5 the 32-bit TIMG12_0,
   TIM3 TIMG4_0, TIM4 TIMG4_1, TIM6 TIMG8_0, TIM7 TIMG8_1, TIM15 and TIM14 TIMG4_2, TIM16 and TIM17 TIMG4_3 */
#define TIM1  ((TIM_TypeDef *)TIMA0_0_BASE)
#define TIM8  ((TIM_TypeDef *)TIMA0_1_BASE)
#define TIM2  ((TIM_TypeDef *)TIMG12_0_BASE)
#define TIM5  ((TIM_TypeDef *)TIMG12_0_BASE)
#define TIM3  ((TIM_TypeDef *)TIMG4_0_BASE)
#define TIM4  ((TIM_TypeDef *)TIMG4_1_BASE)
#define TIM6  ((TIM_TypeDef *)TIMG8_0_BASE)
#define TIM7  ((TIM_TypeDef *)TIMG8_1_BASE)
#define TIM9  ((TIM_TypeDef *)TIMG4_2_BASE)
#define TIM10 ((TIM_TypeDef *)TIMG4_2_BASE)
#define TIM11 ((TIM_TypeDef *)TIMG4_2_BASE)
#define TIM12 ((TIM_TypeDef *)TIMG4_2_BASE)
#define TIM13 ((TIM_TypeDef *)TIMG4_2_BASE)
#define TIM14 ((TIM_TypeDef *)TIMG4_2_BASE)
#define TIM15 ((TIM_TypeDef *)TIMG4_2_BASE)
#define TIM16 ((TIM_TypeDef *)TIMG4_3_BASE)
#define TIM17 ((TIM_TypeDef *)TIMG4_3_BASE)
#define TIM18 ((TIM_TypeDef *)TIMG4_3_BASE)
#define TIM19 ((TIM_TypeDef *)TIMG4_3_BASE)
#define TIM20 ((TIM_TypeDef *)TIMG4_3_BASE)
#define TIM21 ((TIM_TypeDef *)TIMG4_3_BASE)
#define TIM22 ((TIM_TypeDef *)TIMG4_3_BASE)
#define TIM23 ((TIM_TypeDef *)TIMG4_3_BASE)
#define TIM24 ((TIM_TypeDef *)TIMG4_3_BASE)
#else
#define TIM1  ((TIM_TypeDef *)TIMG7_BASE)
#define TIM3  ((TIM_TypeDef *)TIMG7_BASE)
#define TIM2  ((TIM_TypeDef *)TIMG6_BASE)
#define TIM5  ((TIM_TypeDef *)TIMG6_BASE)
#define TIM4  ((TIM_TypeDef *)TIMA0_BASE)
#define TIM8  ((TIM_TypeDef *)TIMA0_BASE)
#define TIM6  ((TIM_TypeDef *)TIMG0_BASE)
#define TIM7  ((TIM_TypeDef *)TIMG0_BASE)
#define TIM9  ((TIM_TypeDef *)TIMG6_BASE)
#define TIM10 ((TIM_TypeDef *)TIMG6_BASE)
#define TIM11 ((TIM_TypeDef *)TIMG6_BASE)
#define TIM12 ((TIM_TypeDef *)TIMG6_BASE)
#define TIM13 ((TIM_TypeDef *)TIMG6_BASE)
#define TIM14 ((TIM_TypeDef *)TIMG0_BASE)
#define TIM15 ((TIM_TypeDef *)TIMG6_BASE)
#define TIM16 ((TIM_TypeDef *)TIMG0_BASE)
#define TIM17 ((TIM_TypeDef *)TIMG0_BASE)
#define TIM18 ((TIM_TypeDef *)TIMG0_BASE)       /* ST's TIM18 to TIM24 (F3, G4 and H7 parts) share a chip timer like TIM14, TIM16 and TIM17 */
#define TIM19 ((TIM_TypeDef *)TIMG0_BASE)
#define TIM20 ((TIM_TypeDef *)TIMG0_BASE)
#define TIM21 ((TIM_TypeDef *)TIMG0_BASE)
#define TIM22 ((TIM_TypeDef *)TIMG0_BASE)
#define TIM23 ((TIM_TypeDef *)TIMG0_BASE)
#define TIM24 ((TIM_TypeDef *)TIMG0_BASE)
#endif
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
/* encoder mode (stm32_hal_enc.inc): ST's values (TIM_SMCR SMS bits) */
#define TIM_ENCODERMODE_TI1 1u
#define TIM_ENCODERMODE_TI2 2u
#define TIM_ENCODERMODE_TI12 3u
typedef enum { HAL_TIM_ACTIVE_CHANNEL_1 = 1, HAL_TIM_ACTIVE_CHANNEL_2 = 2, HAL_TIM_ACTIVE_CHANNEL_3 = 4, HAL_TIM_ACTIVE_CHANNEL_4 = 8, HAL_TIM_ACTIVE_CHANNEL_CLEARED = 0 } HAL_TIM_ActiveChannel;
typedef struct { TIM_TypeDef *Instance; TIM_Base_InitTypeDef Init; HAL_TIM_ActiveChannel Channel; volatile uint32_t State;
                 uint32_t fr_period; uint8_t fr_pwm; uint8_t fr_ic; uint8_t fr_ti_lsi; uint8_t fr_cap_n; uint16_t fr_cap[2]; uint8_t fr_pwm2, fr_ocn_low; struct __DMA_HandleTypeDef *hdma[7]; HAL_LockTypeDef Lock; } TIM_HandleTypeDef;   /* fr_pwm2, fr_ocn_low: one bit per ST channel, set when the program wrote OCMode PWM2 and OCNPolarity LOW (read by the timer trigger and the complementary output) */
#define FR_TIM_HAS_LSI 1       /* this layer's TIM_HandleTypeDef carries fr_ti_lsi (a layer that borrows stm32_hal_extra.c with another handle, such as the AM13 companion, does not) */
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
/* Encoder mode on the chip's quadrature timers (TIMG8 to TIMG11); HAL_ERROR on any other timer. Compiled when the program calls one of these (build.sh passes -DFR_WANT_ENC=1). */
HAL_StatusTypeDef HAL_TIM_Encoder_Init(TIM_HandleTypeDef *h, TIM_Encoder_InitTypeDef *c);
HAL_StatusTypeDef HAL_TIM_Encoder_DeInit(TIM_HandleTypeDef *h);
HAL_StatusTypeDef HAL_TIM_Encoder_Start(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_Encoder_Stop(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_Encoder_Start_IT(TIM_HandleTypeDef *h, uint32_t ch);
HAL_StatusTypeDef HAL_TIM_Encoder_Stop_IT(TIM_HandleTypeDef *h, uint32_t ch);
void HAL_TIM_Encoder_MspInit(TIM_HandleTypeDef *h);
void HAL_TIM_Encoder_MspDeInit(TIM_HandleTypeDef *h);
uint32_t fr_tim_counting_down(TIM_HandleTypeDef *h);
#define __HAL_TIM_IS_TIM_COUNTING_DOWN(h) fr_tim_counting_down(h)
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
/* UART status flags read from the chip: ORE, FE, PE and NE from the raw interrupt status, RXNE, TXE and TC from the FIFO and busy bits; any other flag reads
   as 0. The clear macros take ST's UART_FLAG_x or UART_CLEAR_xF names. test/uart_flags_check.c */
uint32_t fr_uart_get_flag(UART_HandleTypeDef *h, uint32_t flag);
void fr_uart_clear_flag(UART_HandleTypeDef *h, uint32_t flag);
#define __HAL_UART_GET_FLAG(h, f)    fr_uart_get_flag((h), (f))
#define __HAL_UART_CLEAR_FLAG(h, f)  fr_uart_clear_flag((h), (f))
#define __HAL_UART_CLEAR_OREFLAG(h)  fr_uart_clear_flag((h), UART_FLAG_ORE)
#define __HAL_UART_CLEAR_FEFLAG(h)   fr_uart_clear_flag((h), UART_FLAG_FE)
#define __HAL_UART_CLEAR_NEFLAG(h)   fr_uart_clear_flag((h), UART_FLAG_NE)
#define __HAL_UART_CLEAR_PEFLAG(h)   fr_uart_clear_flag((h), UART_FLAG_PE)
#define __HAL_TIM_SET_COMPARE(h, ch, v) fr_tim_set_compare((h), (ch), (v))
#define __HAL_TIM_GET_COMPARE(h, ch)    fr_tim_get_compare((h), (ch))
#define __HAL_TIM_GET_COUNTER(h)        fr_tim_get_counter(h)
#define __HAL_TIM_SET_COUNTER(h, v)     fr_tim_set_counter((h), (v))
#define __HAL_TIM_SET_AUTORELOAD(h, v)  fr_tim_set_autoreload((h), (v))
#define __HAL_TIM_GET_AUTORELOAD(h)     ((h)->Init.Period)
#define __HAL_TIM_SET_PRESCALER(h, v)   fr_tim_set_prescaler((h), (v))
/* the names of ST's older HAL versions (stm32_hal_legacy.h), still in many projects */
#define __HAL_TIM_SetCompare     __HAL_TIM_SET_COMPARE
#define __HAL_TIM_GetCompare     __HAL_TIM_GET_COMPARE
#define __HAL_TIM_SetCounter     __HAL_TIM_SET_COUNTER
#define __HAL_TIM_GetCounter     __HAL_TIM_GET_COUNTER
#define __HAL_TIM_SetAutoreload  __HAL_TIM_SET_AUTORELOAD
#define __HAL_TIM_GetAutoreload  __HAL_TIM_GET_AUTORELOAD
#define __HAL_TIM_PRESCALER      __HAL_TIM_SET_PRESCALER
#define __HAL_TIM_ENABLE_IT(h, it)      fr_tim_enable_it((h), (it), 1)
#define __HAL_TIM_DISABLE_IT(h, it)     fr_tim_enable_it((h), (it), 0)
#define __HAL_TIM_GET_FLAG(h, f)        fr_tim_get_flag((h), (f))
#define __HAL_TIM_CLEAR_FLAG(h, f)      fr_tim_clear_flag((h), (f))
#define __HAL_TIM_CLEAR_IT(h, f)        fr_tim_clear_flag((h), (f))
#define __HAL_TIM_ENABLE(h)             DL_Timer_startCounter((h)->Instance)
#define __HAL_TIM_DISABLE(h)            DL_Timer_stopCounter((h)->Instance)
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *h);
void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *h);
void HAL_TIM_OC_DelayElapsedCallback(TIM_HandleTypeDef *h);
void HAL_TIM_PWM_PulseFinishedCallback(TIM_HandleTypeDef *h);
void HAL_TIM_Base_MspInit(TIM_HandleTypeDef *h);
void HAL_TIM_PWM_MspInit(TIM_HandleTypeDef *h);
void HAL_TIM_IC_MspInit(TIM_HandleTypeDef *h);

/* ---- DMA: memory to memory on one chip channel, plus the handle types ST's peripheral code links to ---- */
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
#define __HAL_DMA_ENABLE_IT(h, it)  ((void)0)
#define __HAL_DMA_DISABLE_IT(h, it) ((void)0)
#define __HAL_DMA_GET_COUNTER(h)    DL_DMA_getTransferSize(DMA, 2)
#define __HAL_DMA_GET_FLAG(h, f)    0u
#define __HAL_DMA_CLEAR_FLAG(h, f)  ((void)0)

/* ---- flash (main memory, 1 kB sectors, 64-bit programming with ECC) ---- */
#ifndef FLASH_BASE
#ifdef __MSPM33C321A__
#define FLASH_BASE 0x10000000u         /* main flash starts at 0x10000000 here, ST's M4 at 0x08000000: use this macro, not a literal (SCB->VTOR = FLASH_BASE | offset) */
#else
#define FLASH_BASE 0x00000000u
#endif         /* a build can move it (-DFLASH_BASE=0x60000u -DFLASH_SIZE=0x10000u) so an ST example that erases "to the end of flash" works on a free window */
#endif
#ifndef FLASH_SIZE
#if defined(__MSPM0G3519__)
#define FLASH_SIZE 0x80000u            /* 512 kB, two 256 kB banks of 1 kB sectors */
#endif
#endif
/* The physical main flash and SRAM of each target (absolute addresses; from the SDK linker files m0p/linker_files/ticlang/<chip>.cmd and, for the MSPM33, m33/linker_files/ticlang/mspm33c321a.cmd):
     G3507, G5187   flash 0x00000000 to 0x00020000 (128 kB), SRAM 0x20200000 to 0x20208000 (32 kB)
     G3519          flash 0x00000000 to 0x00080000 (512 kB), SRAM 0x20200000 to 0x20220000 (two 64 kB banks)
     L2228          flash 0x00000000 to 0x00040000 (256 kB), SRAM 0x20200000 to 0x20208000
     L1306          flash 0x00000000 to 0x00010000 (64 kB; the SDK linker file stops at 0xFFF8), SRAM 0x20000000 to 0x20001000 (4 kB)
     C1104          flash 0x00000000 to 0x00004000 (16 kB), SRAM 0x20000000 to 0x20000400 (1 kB)
     MSPM33C321A    flash 0x10000000 to 0x10100000 (1 MB), SRAM 0x30000000 to 0x30040000 (256 kB)
   HAL_FLASHEx_Erase, HAL_FLASH_Program and fr_app_valid refuse anything outside them. Builds can override with -DFR_FLASH_CHIP_END=... and -DFR_SRAM_END=.... */
#ifdef __MSPM33C321A__
#define FR_FLASH_PHYS_BASE 0x10000000u
#else
#define FR_FLASH_PHYS_BASE 0x00000000u
#endif
#ifndef FR_FLASH_CHIP_END            /* the small boards set theirs in fr_small.h */
#if defined(__MSPM33C321A__)
#define FR_FLASH_CHIP_END 0x10100000u
#elif defined(__MSPM0G3519__)
#define FR_FLASH_CHIP_END 0x00080000u
#elif defined(__MSPM0L2228__)
#define FR_FLASH_CHIP_END 0x00040000u
#else
#define FR_FLASH_CHIP_END 0x00020000u    /* G3507 and G5187 */
#endif
#endif
#if defined(FR_BOARD_L1306)
#define FR_SRAM_BASE 0x20000000u
#define FR_SRAM_END  0x20001000u
#elif defined(FR_BOARD_C1104)
#define FR_SRAM_BASE 0x20000000u
#define FR_SRAM_END  0x20000400u
#elif defined(__MSPM33C321A__)
#define FR_SRAM_BASE 0x30000000u
#define FR_SRAM_END  0x30040000u
#elif defined(__MSPM0G3519__)
#define FR_SRAM_BASE 0x20200000u
#define FR_SRAM_END  0x20220000u
#else
#define FR_SRAM_BASE 0x20200000u
#define FR_SRAM_END  0x20208000u
#endif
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

/* Error_Handler is the user's: ST projects declare it in main.h or main.c (the layer has a weak body for projects that omit it) */

#include "stm32_hal_rcc.h"      /* RCC and clock gate names with a meaning here, before the generated ones */
#include "stm32_hal_eth.h"      /* generated: the Ethernet HAL's types and signatures (no MAC behind them here) */
#include "stm32_hal_cortex.h"      /* the Cortex MPU HAL; before the names file, whose placeholder values would otherwise win */
#include "stm32_hal_compat.h"
#include "stm32_hal_boot.h"
#include "stm32_ll_mspm0.h"
#ifdef FR_SMALL
#include "stm32_hal_lptim.h"   /* ST LPTIM pulse counter on the small boards (TIMG1 or TIMG8, proven on hardware); the other boards use stm32_hal_more.h */
#else
#include "stm32_hal_more.h"     /* LPTIM, MPU, DMA callbacks and a few names: hand-written */
#ifdef __MSPM0L2228__
#define FR_OWNS_LCD    /* the LP-MSPM0L2228 has the segment LCD: stm32_hal_lcd_l2228.h owns its types and calls */
#endif
#ifdef __MSPM33C321A__
#define FR_OWNS_CRYP   /* the LP-MSPM33C321A has the AES engine, the TRNG and a software hash: stm32_hal_cryp_mspm33.h */
#define FR_OWNS_RNG
#define FR_OWNS_HASH
#endif
#include "stm32_hal_absent.h"   /* generated: types, names and failing calls for the ST modules the chip has no block for */
#endif
#if defined(__MSPM0G5187__) && !defined(__MSPM33C321A__)
#include "stm32_ll_adc_rename.h"
#endif
#ifdef __MSPM33C321A__
#include "stm32_hal_cryp_mspm33.h"   /* HAL_CRYP, HAL_RNG, HAL_HASH on the chip's AES and TRNG, before the generated names */
#include "stm32_hal_mpu_mspm33.h"    /* HAL_MPU_* on the ARMv8-M MPU and HAL_DMA_RegisterCallback */
#endif
#include "stm32_ll_names.h"   /* generated: the LL_ names this layer does not implement */
#if defined(__MSPM0G5187__) && !defined(__MSPM33C321A__)
#include "stm32_ll_adc_unrename.h"
#endif
#include "stm32_hal_names.h"   /* last: every name the layer did not define itself, accepted with no effect */
/* frl port writes fr_project_names.h next to st_pinmap.h: an #undef for each ST instance name (LCD, CAN) that the project's own chip does not have and that its
   code uses as an identifier of its own. On ST's headers that name does not exist for the chip; here every family's names are present at once. */
#if defined(FR_ST_PINMAP) && defined(__has_include)
#if __has_include("fr_project_names.h")
#include "fr_project_names.h"
#endif
#endif
#include "stm32_ll_rcc_post.h"   /* the real LL_RCC calls, after the stubs they replace */

#if defined(FR_ST_PINMAP) && !defined(FR_SDK_CONFIG_TU)
#include "st_pinmap.h"   /* cubemx/ioc2ti.py output: ST pin -> TI pin table and the remap hooks used in stm32_hal_mspm0.c */
#else
#define fr_st_remap1(port, mask) (0)
#define fr_st_init_split(port, in) (0)
#endif
#ifdef __cplusplus
}
#endif
/* A project's own stm32xxxx_hal_conf.h carries constants the middleware reads (ETH_MAC_ADDR0, ETH_RX_BUF_SIZE, TICK_INT_PRIORITY). ST's HAL header includes it;
 * the layer does not, unless the build names it: -DFR_APP_HAL_CONF=\"stm32f4xx_hal_conf.h\" (the middleware suite does). */
#ifdef FR_APP_HAL_CONF
#include FR_APP_HAL_CONF
#endif
#endif

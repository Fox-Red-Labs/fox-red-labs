/* stm32wb_tiport.h: the one header every ST header name (stm32wbxx_hal.h, stm32wbxx_ll_*.h, stm32wbxx.h, stm32wbxx_nucleo.h ...)
 * forwards to, for ST's BLE applications (STM32WB, STM32WBA) built on a TI SimpleLink chip (CC2340R5, CC2755P10).
 * The chip-specific parts of ST's HAL are not here: the BLE controller is TI's stack (see st_vctrl.c), so this header only gives the
 * application what it touches: GPIO, tick, LEDs and button, the handle types, and the names and types ST's headers define. */
#ifndef STM32WB_TIPORT_H
#define STM32WB_TIPORT_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "cmsis_compiler.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FR_IRQ_NONE 0
typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;
typedef enum { HAL_UNLOCKED = 0, HAL_LOCKED = 1 } HAL_LockTypeDef;
typedef enum { RESET = 0, SET = !RESET } FlagStatus, ITStatus;
typedef enum { DISABLE = 0, ENABLE = !DISABLE } FunctionalState;
typedef enum { SUCCESS = 0, ERROR = !SUCCESS } ErrorStatus;
#ifndef __IO
#define __IO volatile
#define __IM volatile const
#define __OM volatile
#define __IOM volatile
#endif
#ifndef UNUSED
#define UNUSED(x) ((void)(x))
#endif
#define HAL_MAX_DELAY 0xFFFFFFFFU
#define SET_BIT(R, B) ((R) |= (B))
#define CLEAR_BIT(R, B) ((R) &= ~(B))
#define READ_BIT(R, B) ((R) & (B))
#define CLEAR_REG(R) ((R) = 0)
#define WRITE_REG(R, V) ((R) = (V))
#define READ_REG(R) ((R))
#define MODIFY_REG(R, C, S) ((R) = (((R) & ~(C)) | (S)))
#ifndef __weak
#define __weak __attribute__((weak))
#endif
#ifndef __packed
#define __packed __attribute__((packed))
#endif
#define __HAL_LOCK(__H__) do { if ((__H__)->Lock == HAL_LOCKED) return HAL_BUSY; (__H__)->Lock = HAL_LOCKED; } while (0)
#define __HAL_UNLOCK(__H__) do { (__H__)->Lock = HAL_UNLOCKED; } while (0)
#define __HAL_LINKDMA(h, f, d) do { (h)->f = &(d); (d).Parent = &(h); } while (0)

/* The names and types ST's headers define: generated, see REGENERATE.md. The hand-written ones below take precedence (#ifndef). */
typedef struct { uint32_t Dummy; } FR_PeriphDummy_t;
typedef struct { uint32_t IPCCBR; uint32_t Dummy; } FLASH_TypeDef;     /* the one register ST's shci.c reads to find the mailbox table; see st_tl.c */
typedef struct { uint32_t SSR; uint32_t Dummy; } RTC_TypeDef;       /* the sub-second counter ST's heart rate application reads; counts down at 2048 Hz like the RTC at LSE/16 */
typedef FR_PeriphDummy_t GPIO_TypeDef, IPCC_TypeDef, EXTI_TypeDef, PWR_TypeDef, RCC_TypeDef, SysTick_Type,
                         USART_TypeDef, SPI_TypeDef, I2C_TypeDef, TIM_TypeDef, ADC_TypeDef, DMA_TypeDef, DMA_Channel_TypeDef, SYSCFG_TypeDef,
                         DBGMCU_TypeDef, HSEM_TypeDef, RNG_TypeDef, CRC_TypeDef, LPUART_TypeDef, IWDG_TypeDef, WWDG_TypeDef, LPTIM_TypeDef;
typedef int IRQn_Type;
typedef struct { uint32_t CPUID, ICSR, VTOR, AIRCR, SCR, CCR, SHP[12], SHCSR, CFSR, HFSR, DFSR, MMFAR, BFAR, AFSR, PFR[2], DFR, ADR, MMFR[4], ISAR[5], RESERVED0[5], CPACR; } SCB_Type;   /* a RAM copy: ST code that stores to it on an STM32 must not reach the TI chip's own System Control Block */
extern SCB_Type FR_SCB;
#define SCB (&FR_SCB)
#define USE_STM32WBXX_NUCLEO 1
#define USE_STM32WBAXX_NUCLEO 1
#define USE_NUCLEO_64 1
extern FLASH_TypeDef FR_FLASH;
extern RTC_TypeDef *FR_RtcRegs(void);
extern IPCC_TypeDef FR_IPCC;
extern uint32_t FR_MB_RefTableAddr(void);
#define FLASH (&FR_FLASH)
#define RTC FR_RtcRegs()
#define RTC_SSR_SS 0x0000FFFFu
#define IPCC (&FR_IPCC)
#define FLASH_IPCCBR_IPCCDBA 0x3FFFu
#define SRAM2A_BASE FR_MB_RefTableAddr()
#define HSE_VALUE 32000000U
#define HSI_VALUE 16000000U
#define LSE_VALUE 32768U
#define LSI_VALUE 32000U
#define HSE_STARTUP_TIMEOUT 100U
#define LSE_STARTUP_TIMEOUT 5000U
#define VDD_VALUE 3300U
#define TICK_INT_PRIORITY 0U
#define USE_HAL_DRIVER 1
#include "stm32wb_types.h"

/* GPIO on TI Drivers: a pin is a DIO number in the low 8 bits of GPIO_PIN_x; the LED and button wiring is the board's (see st_hal_tiport.c) */
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET } GPIO_PinState;
#define GPIOA ((GPIO_TypeDef *)0x48000000UL)
#define GPIOB ((GPIO_TypeDef *)0x48000400UL)
#define GPIOC ((GPIO_TypeDef *)0x48000800UL)
#define GPIOD ((GPIO_TypeDef *)0x48000C00UL)
#define GPIOE ((GPIO_TypeDef *)0x48001000UL)
#define GPIOH ((GPIO_TypeDef *)0x48001C00UL)
#define GPIO_PIN_0 0x0001u
#define GPIO_PIN_1 0x0002u
#define GPIO_PIN_2 0x0004u
#define GPIO_PIN_3 0x0008u
#define GPIO_PIN_4 0x0010u
#define GPIO_PIN_5 0x0020u
#define GPIO_PIN_6 0x0040u
#define GPIO_PIN_7 0x0080u
#define GPIO_PIN_8 0x0100u
#define GPIO_PIN_9 0x0200u
#define GPIO_PIN_10 0x0400u
#define GPIO_PIN_11 0x0800u
#define GPIO_PIN_12 0x1000u
#define GPIO_PIN_13 0x2000u
#define GPIO_PIN_14 0x4000u
#define GPIO_PIN_15 0x8000u
#define GPIO_PIN_All 0xFFFFu
#define GPIO_MODE_INPUT 0u
#define GPIO_MODE_OUTPUT_PP 1u
#define GPIO_MODE_OUTPUT_OD 2u
#define GPIO_MODE_AF_PP 3u
#define GPIO_MODE_ANALOG 4u
#define GPIO_MODE_IT_RISING 5u
#define GPIO_MODE_IT_FALLING 6u
#define GPIO_MODE_IT_RISING_FALLING 7u
#define GPIO_NOPULL 0u
#define GPIO_PULLUP 1u
#define GPIO_PULLDOWN 2u
#define GPIO_SPEED_FREQ_LOW 0u
#define GPIO_SPEED_FREQ_MEDIUM 1u
#define GPIO_SPEED_FREQ_HIGH 2u
#define GPIO_SPEED_FREQ_VERY_HIGH 3u
void HAL_GPIO_Init(GPIO_TypeDef *port, GPIO_InitTypeDef *init);
void HAL_GPIO_DeInit(GPIO_TypeDef *port, uint32_t pin);
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin);
void HAL_GPIO_TogglePin(GPIO_TypeDef *port, uint16_t pin);
void HAL_GPIO_EXTI_Callback(uint16_t pin);
void HAL_GPIO_EXTI_IRQHandler(uint16_t pin);


/* the Nucleo boards' LEDs and buttons (ST's BSP names) on the LaunchPad kit's: st_hal_tiport.c maps LED1..3 and SW1..3 to what the board has */
typedef enum { LED1 = 0, LED2 = 1, LED3 = 2, LED_BLUE = LED1, LED_GREEN = LED2, LED_RED = LED3 } Led_TypeDef;
typedef enum { BUTTON_SW1 = 0, BUTTON_SW2 = 1, BUTTON_SW3 = 2, B1 = 0, B2 = 1, B3 = 2, BUTTON_USER = 0 } Button_TypeDef;
typedef enum { BUTTON_MODE_GPIO = 0, BUTTON_MODE_EXTI = 1 } ButtonMode_TypeDef;
#define BUTTON_SW1_PIN GPIO_PIN_4
#define BUTTON_SW2_PIN GPIO_PIN_0
#define BUTTON_SW3_PIN GPIO_PIN_1
#define BUTTON_SW1_GPIO_PORT GPIOC
#define BUTTON_SW2_GPIO_PORT GPIOD
#define BUTTON_SW3_GPIO_PORT GPIOD
#define LED1_PIN GPIO_PIN_5
#define LED2_PIN GPIO_PIN_0
#define LED3_PIN GPIO_PIN_1
#define LED1_GPIO_PORT GPIOB
#define LED2_GPIO_PORT GPIOB
#define LED3_GPIO_PORT GPIOB
#define BSP_ERROR_NONE 0
#define BSP_ERROR_WRONG_PARAM -2
#define LEDn 3
#define BUTTONn 3
int32_t BSP_LED_Init(Led_TypeDef led);
int32_t BSP_LED_DeInit(Led_TypeDef led);
int32_t BSP_LED_On(Led_TypeDef led);
int32_t BSP_LED_Off(Led_TypeDef led);
int32_t BSP_LED_Toggle(Led_TypeDef led);
int32_t BSP_LED_GetState(Led_TypeDef led);
int32_t BSP_PB_Init(Button_TypeDef button, ButtonMode_TypeDef mode);
int32_t BSP_PB_DeInit(Button_TypeDef button);
int32_t BSP_PB_GetState(Button_TypeDef button);
void BSP_PB_Callback(Button_TypeDef button);
void BSP_PB_IRQHandler(Button_TypeDef button);

/* time */
HAL_StatusTypeDef HAL_Init(void);
uint32_t HAL_GetTick(void);
void HAL_Delay(uint32_t ms);
void HAL_IncTick(void);
void HAL_SuspendTick(void);
void HAL_ResumeTick(void);
uint32_t HAL_GetUIDw0(void);
uint32_t HAL_GetUIDw1(void);
uint32_t HAL_GetUIDw2(void);
extern uint32_t SystemCoreClock;
void Error_Handler(void);
void HAL_NVIC_SetPriority(IRQn_Type irq, uint32_t pre, uint32_t sub);
void HAL_NVIC_EnableIRQ(IRQn_Type irq);
void HAL_NVIC_DisableIRQ(IRQn_Type irq);
void HAL_NVIC_SystemReset(void);

/* handle types the applications declare or pass around */
typedef struct { void *Instance; uint32_t Init[8]; HAL_LockTypeDef Lock; uint32_t State; } RTC_HandleTypeDef;
typedef struct { void *Instance; uint32_t Init[8]; HAL_LockTypeDef Lock; uint32_t State; uint32_t ErrorCode; uint8_t *pTxBuffPtr; uint16_t TxXferSize; uint16_t TxXferCount;
                 uint8_t *pRxBuffPtr; uint16_t RxXferSize; uint16_t RxXferCount; } UART_HandleTypeDef;
typedef struct { void *Instance; uint32_t Init[8]; HAL_LockTypeDef Lock; uint32_t State; } IPCC_HandleTypeDef, RNG_HandleTypeDef, PKA_HandleTypeDef, CRYP_HandleTypeDef;
typedef struct { uint32_t Line; void (*PendingCallback)(void); } EXTI_HandleTypeDef;
typedef struct { uint32_t Line; uint32_t Mode; uint32_t Trigger; uint32_t GPIOSel; } EXTI_ConfigTypeDef_fr;

#include "stm32wb_tiport_ll.h"
#include "stm32wb_names.h"
#include "stm32wb_ll_names.h"

#ifdef __cplusplus
}
#endif
#endif

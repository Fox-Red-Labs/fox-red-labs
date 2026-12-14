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

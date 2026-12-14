/* The measure for a family with no HAL layer yet: only the generated name and type headers the MSPM0 layer ships
   (stm32_hal_types.h, stm32_hal_names.h, stm32_ll_names.h) plus the five enums every ST header starts with.
   No function is declared and none has a body, so a file passes only if it calls no HAL_/LL_/BSP_ function.
   With FR_NAMES_TI_DRIVERS defined, TI Drivers' own GPIO, UART2, SPI and I2C headers are included first, to see whether their names clash with ST's. */
#ifndef FR_NAMES_ONLY_H
#define FR_NAMES_ONLY_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef FR_NAMES_TI_DRIVERS
#include <ti/drivers/GPIO.h>
#include <ti/drivers/UART2.h>
#include <ti/drivers/SPI.h>
#include <ti/drivers/I2C.h>
#endif
#define __IO volatile
#define __weak __attribute__((weak))
#define UNUSED(x) ((void)(x))
#define HAL_MAX_DELAY 0xFFFFFFFFu
typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;
typedef enum { HAL_UNLOCKED = 0, HAL_LOCKED = 1 } HAL_LockTypeDef;
typedef enum { RESET = 0, SET = 1 } FlagStatus, ITStatus;
typedef enum { DISABLE = 0, ENABLE = 1 } FunctionalState;
typedef enum { SUCCESS = 0, ERROR = 1 } ErrorStatus;
#include "stm32_hal_types.h"
#include "stm32_hal_names.h"
#include "stm32_ll_names.h"
#endif

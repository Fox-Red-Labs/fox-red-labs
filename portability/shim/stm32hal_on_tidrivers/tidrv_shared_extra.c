/* The MSPM0 layer's accepted-no-effect and not-supported calls, compiled unchanged. Source: stm32_hal_extra.c. */
#include "stm32_hal_tidrivers.h"
/* HAL_UART_DeInit is this layer's own (it closes the UART2 instance); the shared one is kept under another name. */
#define HAL_UART_DeInit fr_shared_HAL_UART_DeInit
#include "stm32_hal_extra.c"
#undef HAL_UART_DeInit

/* Just enough HAL for sd_spi_diskio.c to compile on the host (the test supplies a scripted SD card behind HAL_SPI_*). */
#ifndef FAKE_STM32_HAL_MSPM0_H
#define FAKE_STM32_HAL_MSPM0_H
#include <stdint.h>
typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;
typedef struct { uint32_t BaudRatePrescaler; } SPI_InitTypeDef;
typedef struct { SPI_InitTypeDef Init; } SPI_HandleTypeDef;
typedef struct { int dummy; } GPIO_TypeDef;
#define SPI_BAUDRATEPRESCALER_256 256u
#define GPIO_PIN_RESET 0
#define GPIO_PIN_SET 1
typedef int GPIO_PinState;
void HAL_GPIO_WritePin(GPIO_TypeDef *p, uint16_t pin, GPIO_PinState s);
HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef *h);
HAL_StatusTypeDef HAL_SPI_Transmit(SPI_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t to);
HAL_StatusTypeDef HAL_SPI_TransmitReceive(SPI_HandleTypeDef *h, uint8_t *t, uint8_t *r, uint16_t n, uint32_t to);
uint32_t HAL_GetTick(void);
#endif

/* SPI driver on ST's HAL: SPI1, controller, mode 0, 8 bits, MSB first. */
#include "drv.h"
static SPI_HandleTypeDef hspi1;
void spi_init(void) {
  hspi1.Instance = SPI1;
  hspi1.Init.Mode = SPI_MODE_MASTER;
  hspi1.Init.Direction = SPI_DIRECTION_2LINES;
  hspi1.Init.DataSize = SPI_DATASIZE_8BIT;
  hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
  hspi1.Init.CLKPhase = SPI_PHASE_1EDGE;
  hspi1.Init.NSS = SPI_NSS_SOFT;
  hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_16;
  hspi1.Init.FirstBit = SPI_FIRSTBIT_MSB;
  hspi1.Init.TIMode = SPI_TIMODE_DISABLE;
  hspi1.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
  HAL_SPI_Init(&hspi1);
}
int spi_exchange(const uint8_t *tx, uint8_t *rx, uint16_t n) { return HAL_SPI_TransmitReceive(&hspi1, (uint8_t *)tx, rx, n, 100) == HAL_OK ? 0 : 1; }

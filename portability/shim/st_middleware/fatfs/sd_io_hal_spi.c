/* The four SD_IO_* functions that ST's board support packages write in stm32xxxx_nucleo.c and that ST's Adafruit-shield SD driver
 * (Drivers/BSP/Adafruit_Shield/stm32_adafruit_sd.c) calls. With these over the HAL's SPI and GPIO, ST's own BSP_SD_* code and its
 * FatFs sd_diskio.c run unchanged. Pin and handle are set at build time or by the application:
 *   -DFR_SD_CS_PORT=GPIOB -DFR_SD_CS_PIN=GPIO_PIN_6    and an SPI handle named hnucleo_Spi (ST's own name) defined by the application or here with FR_SD_SPI_INSTANCE=SPI1. */
#include "stm32_hal_mspm0.h"

#ifdef FR_SD_SPI_INSTANCE
SPI_HandleTypeDef hnucleo_Spi = { .Instance = FR_SD_SPI_INSTANCE, .Init = { SPI_MODE_MASTER, 0, 8, 0, 0, 0, SPI_BAUDRATEPRESCALER_256, 0 } };
#else
extern SPI_HandleTypeDef hnucleo_Spi;
#endif
#ifndef FR_SD_CS_PORT
#define FR_SD_CS_PORT GPIOB
#define FR_SD_CS_PIN  GPIO_PIN_6
#endif

void SD_IO_Init(void) {
  GPIO_InitTypeDef g = { 0 };
  g.Pin = FR_SD_CS_PIN; g.Mode = GPIO_MODE_OUTPUT_PP; g.Pull = GPIO_PULLUP; g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  HAL_GPIO_Init(FR_SD_CS_PORT, &g);
  HAL_GPIO_WritePin(FR_SD_CS_PORT, FR_SD_CS_PIN, GPIO_PIN_SET);
  hnucleo_Spi.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_256;   /* the card starts below 400 kHz; ST's driver sets no speed, ST's BSP picked one in SPIx_Init */
  HAL_SPI_Init(&hnucleo_Spi);
  uint8_t d = 0xFF; for (int i = 0; i < 10; i++) HAL_SPI_Transmit(&hnucleo_Spi, &d, 1, 100);   /* 80 clocks with CS high */
}
void SD_IO_CSState(uint8_t state) { HAL_GPIO_WritePin(FR_SD_CS_PORT, FR_SD_CS_PIN, state ? GPIO_PIN_SET : GPIO_PIN_RESET); }
void SD_IO_WriteReadData(const uint8_t *DataIn, uint8_t *DataOut, uint16_t DataLength) { HAL_SPI_TransmitReceive(&hnucleo_Spi, (uint8_t *)DataIn, DataOut, DataLength, 1000); }
uint8_t SD_IO_WriteByte(uint8_t Data) { uint8_t r = 0xFF; HAL_SPI_TransmitReceive(&hnucleo_Spi, &Data, &r, 1, 1000); return r; }

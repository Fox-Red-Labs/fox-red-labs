/* An SD or SDHC card in SPI mode as a FatFs disk, over the HAL's SPI and GPIO calls (HAL_SPI_TransmitReceive, HAL_GPIO_WritePin).
 * The application sets the three fields of fr_sd_spi (its SPI handle, the chip-select pin) and calls FATFS_LinkDriver(&SD_SPI_Driver, path). */
#ifndef FR_SD_SPI_DISKIO_H
#define FR_SD_SPI_DISKIO_H
#include "ff_gen_drv.h"
typedef struct { SPI_HandleTypeDef *hspi; GPIO_TypeDef *cs_port; uint16_t cs_pin; uint32_t fast_prescaler; } FrSdSpiConfig;
extern FrSdSpiConfig fr_sd_spi;     /* fast_prescaler: SPI_BAUDRATEPRESCALER_x used after the card is up (0 keeps the handle's own); the card is started at the slowest setting */
extern const Diskio_drvTypeDef SD_SPI_Driver;
#endif

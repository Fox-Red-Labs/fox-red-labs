/* SPI driver on DriverLib: SPI1 as controller, mode 0, 8 bits, MSB first; PB9 SCLK, PB8 PICO, PB7 POCI. */
#include "ti_msp_dl_config.h"
#include "../drv.h"
#ifdef NP_SPI_BARE_NAME
#define SPI_BLK SPI1                      /* -DNP_SPI_BARE_NAME: DriverLib's own name, to show what the layer's header does to it */
#else
#define SPI_BLK ((SPI_Regs *)SPI1_BASE)
#endif   /* not the name SPI1: with the layer's header in force SPI1 is ST's instance type */
void spi_init(void) {
  DL_SPI_reset(SPI_BLK); DL_SPI_enablePower(SPI_BLK); delay_cycles(16);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM26, IOMUX_PINCM26_PF_SPI1_SCLK);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM25, IOMUX_PINCM25_PF_SPI1_PICO);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM24, IOMUX_PINCM24_PF_SPI1_POCI);
  static const DL_SPI_ClockConfig cc = { .clockSel = DL_SPI_CLOCK_BUSCLK, .divideRatio = DL_SPI_CLOCK_DIVIDE_RATIO_1 };
  DL_SPI_setClockConfig(SPI_BLK, &cc);
  static const DL_SPI_Config c = { .mode = DL_SPI_MODE_CONTROLLER, .frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL0_PHA0, .parity = DL_SPI_PARITY_NONE,
                                   .dataSize = DL_SPI_DATA_SIZE_8, .bitOrder = DL_SPI_BIT_ORDER_MSB_FIRST, .chipSelectPin = DL_SPI_CHIP_SELECT_0 };
  DL_SPI_init(SPI_BLK, &c);
  DL_SPI_setBitRateSerialClockDivider(SPI_BLK, 7);          /* 32 MHz / (2 * 8) = 2 MHz */
#ifdef FR_SPI_INTERNAL_LOOPBACK
  DL_SPI_enableLoopbackMode(SPI_BLK);                       /* the block joins its output to its input: no wire */
#endif
  DL_SPI_enable(SPI_BLK);
}
int spi_exchange(const uint8_t *tx, uint8_t *rx, uint16_t n) {
  for (uint16_t k = 0; k < n; k++) {
    DL_SPI_transmitData8(SPI_BLK, tx[k]);
    uint32_t spin = 0;
    while (DL_SPI_isRXFIFOEmpty(SPI_BLK)) if (++spin > 200000u) return 1;
    rx[k] = DL_SPI_receiveData8(SPI_BLK);
  }
  uint32_t spin = 0;
  while (DL_SPI_isBusy(SPI_BLK)) if (++spin > 200000u) return 1;
  return 0;
}

#include "SPI.h"
#include "pins.h"
MspSPI SPI;

void MspSPI::begin()
{
  static const DL_SPI_ClockConfig clk = { DL_SPI_CLOCK_BUSCLK, DL_SPI_CLOCK_DIVIDE_RATIO_1 };
  DL_SPI_Config cfg = {};   /* was uninitialized: stack bytes in chipSelectPin were OR-ed into CTL0 and gave 16-bit frames in one run and 32-bit frames in two (bench 2026-11-13) */
  cfg.chipSelectPin = DL_SPI_CHIP_SELECT_NONE;
  cfg.mode = DL_SPI_MODE_CONTROLLER;
  cfg.frameFormat = DL_SPI_FRAME_FORMAT_MOTO3_POL0_PHA0;
  cfg.parity = DL_SPI_PARITY_NONE;
  cfg.dataSize = DL_SPI_DATA_SIZE_8;
  cfg.bitOrder = DL_SPI_BIT_ORDER_MSB_FIRST;
  DL_SPI_reset(SPI1);
  DL_SPI_enablePower(SPI1);
  delay_cycles(32);
  DL_GPIO_initPeripheralOutputFunction(pin_iomux(PIN_SPI_SCK), IOMUX_PINCM26_PF_SPI1_SCLK);
  DL_GPIO_initPeripheralOutputFunction(pin_iomux(PIN_SPI_MOSI), IOMUX_PINCM25_PF_SPI1_PICO);
  DL_GPIO_initPeripheralInputFunction(pin_iomux(PIN_SPI_MISO), IOMUX_PINCM24_PF_SPI1_POCI);
  DL_SPI_setClockConfig(SPI1, (DL_SPI_ClockConfig *)&clk);
  DL_SPI_init(SPI1, &cfg);
  DL_SPI_setFIFOThreshold(SPI1, DL_SPI_RX_FIFO_LEVEL_1_2_FULL, DL_SPI_TX_FIFO_LEVEL_1_2_EMPTY);
  DL_SPI_enable(SPI1);
  begun_ = true;
  haveCurrent_ = false;
  apply(legacy_);
}
void MspSPI::end() { begun_ = false; DL_SPI_disable(SPI1); haveCurrent_ = false; }

void MspSPI::apply(const SPISettings &s)
{
  if (haveCurrent_ && s == current_) return;
  uint32_t want = s.getClockFreq() ? s.getClockFreq() : 1;   /* SCK = 32 MHz / (2 * (SCR + 1)) */
  uint32_t scr = 0;
  while (scr < 1023 && (F_CPU / (2 * (scr + 1))) > want) scr++;
  DL_SPI_FRAME_FORMAT ff;
  switch (s.getDataMode()) {
  case SPI_MODE1: ff = DL_SPI_FRAME_FORMAT_MOTO3_POL0_PHA1; break;
  case SPI_MODE2: ff = DL_SPI_FRAME_FORMAT_MOTO3_POL1_PHA0; break;
  case SPI_MODE3: ff = DL_SPI_FRAME_FORMAT_MOTO3_POL1_PHA1; break;
  default:        ff = DL_SPI_FRAME_FORMAT_MOTO3_POL0_PHA0; break;
  }
  DL_SPI_disable(SPI1);
  DL_SPI_setFrameFormat(SPI1, ff);
  DL_SPI_setBitOrder(SPI1, s.getBitOrder() == LSBFIRST ? DL_SPI_BIT_ORDER_LSB_FIRST : DL_SPI_BIT_ORDER_MSB_FIRST);
  DL_SPI_setBitRateSerialClockDivider(SPI1, scr);
  DL_SPI_enable(SPI1);
  current_ = s;
  haveCurrent_ = true;
}
void MspSPI::beginTransaction(SPISettings settings) { if (!begun_) begin(); apply(settings); }
void MspSPI::endTransaction(void) {}

/* Send count bytes and receive count bytes, at most 4 in flight so the receive FIFO cannot overflow.
   Received bytes go back into buf unless buf is in flash. */
static void spi_xfer(uint8_t *buf, size_t count)
{
  const bool writeback = (uintptr_t)buf >= 0x20000000UL;
  size_t tx = 0, rx = 0;
  while (!DL_SPI_isRXFIFOEmpty(SPI1)) (void)DL_SPI_receiveData8(SPI1);
  while (rx < count) {
    while (tx < count && (tx - rx) < 4 && !DL_SPI_isTXFIFOFull(SPI1)) { DL_SPI_transmitData8(SPI1, buf[tx]); tx++; }
    while (rx < tx && !DL_SPI_isRXFIFOEmpty(SPI1)) {
      uint8_t v = DL_SPI_receiveData8(SPI1);
      if (writeback) buf[rx] = v;
      rx++;
    }
  }
  while (DL_SPI_isBusy(SPI1)) ;
}
uint8_t MspSPI::transfer(uint8_t data) { spi_xfer(&data, 1); return data; }
uint16_t MspSPI::transfer16(uint16_t data)
{
  uint8_t b[2] = { (uint8_t)(data >> 8), (uint8_t)data };
  if (current_.getBitOrder() == LSBFIRST) { b[0] = (uint8_t)data; b[1] = (uint8_t)(data >> 8); }
  spi_xfer(b, 2);
  return current_.getBitOrder() == LSBFIRST ? (uint16_t)(b[0] | (b[1] << 8)) : (uint16_t)((b[0] << 8) | b[1]);
}
void MspSPI::transfer(void *buf, size_t count) { if (count) spi_xfer((uint8_t *)buf, count); }
void MspSPI::usingInterrupt(int) {}
void MspSPI::notUsingInterrupt(int) {}
void MspSPI::attachInterrupt() { core_unsupported("SPI.attachInterrupt (target mode)"); }
void MspSPI::detachInterrupt() {}

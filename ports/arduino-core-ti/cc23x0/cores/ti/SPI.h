/* SPI on TI's SPI driver instance 0 (DMA), controller mode: SCK DIO18, MOSI DIO13, MISO DIO12 (BoosterPack header pins
   7, 15, 14). Chip select is the sketch's job (GPIO). The hardware sends most significant bit first; LSBFIRST is done by
   reversing each byte in software. Speed is up to 12 MHz. */
#ifndef SPI_H
#define SPI_H
#include "Arduino.h"
#include "api/HardwareSPI.h"

#define SPI_CLOCK_DIV2   2
#define SPI_CLOCK_DIV4   4
#define SPI_CLOCK_DIV8   8
#define SPI_CLOCK_DIV16  16
#define SPI_CLOCK_DIV32  32
#define SPI_CLOCK_DIV64  64
#define SPI_CLOCK_DIV128 128

class F3SPI : public arduino::HardwareSPI {
public:
  void begin() override;
  void end() override;
  void beginTransaction(SPISettings settings) override;
  void endTransaction(void) override;
  uint8_t transfer(uint8_t data) override;
  uint16_t transfer16(uint16_t data) override;
  void transfer(void *buf, size_t count) override;
  void usingInterrupt(int) override;
  void notUsingInterrupt(int) override;
  void attachInterrupt() override;
  void detachInterrupt() override;
  /* the pre-transaction calls older libraries still use */
  void setBitOrder(BitOrder o) { legacy_ = SPISettings(legacy_.getClockFreq(), o, (SPIMode)legacy_.getDataMode()); apply(legacy_); }
  void setDataMode(uint8_t m) { legacy_ = SPISettings(legacy_.getClockFreq(), legacy_.getBitOrder(), (SPIMode)m); apply(legacy_); }
  void setClockDivider(uint32_t d) { legacy_ = SPISettings(F_CPU / d, legacy_.getBitOrder(), (SPIMode)legacy_.getDataMode()); apply(legacy_); }
private:
  bool begun_ = false;
  SPISettings current_, legacy_ = SPISettings(4000000, MSBFIRST, SPI_MODE0);
  bool haveCurrent_ = false;
  void apply(const SPISettings &s);
};
extern F3SPI SPI;
#endif

#include "SPI.h"
extern "C" {
#include <ti/drivers/SPI.h>
}
#include "ti_drivers_config.h"
F3SPI SPI;
static SPI_Handle sh;

void F3SPI::begin() { begun_ = true; haveCurrent_ = false; apply(legacy_); }
void F3SPI::end() { begun_ = false; if (sh) { SPI_close(sh); sh = 0; } haveCurrent_ = false; }

void F3SPI::apply(const SPISettings &s)
{
  if (haveCurrent_ && sh && s == current_) return;
  if (sh) { SPI_close(sh); sh = 0; }
  SPI_Params p;
  SPI_Params_init(&p);
  p.mode = ::SPI_CONTROLLER;
  p.transferMode = SPI_MODE_BLOCKING;
  p.dataSize = 8;
  p.bitRate = s.getClockFreq() ? s.getClockFreq() : 1000000;
  if (p.bitRate > 12000000) p.bitRate = 12000000;
  switch (s.getDataMode()) {
  case SPI_MODE1: p.frameFormat = SPI_POL0_PHA1; break;
  case SPI_MODE2: p.frameFormat = SPI_POL1_PHA0; break;
  case SPI_MODE3: p.frameFormat = SPI_POL1_PHA1; break;
  default:        p.frameFormat = SPI_POL0_PHA0; break;
  }
  sh = SPI_open(CONFIG_SPI_0, &p);
  current_ = s;
  haveCurrent_ = true;
}
void F3SPI::beginTransaction(SPISettings settings) { if (!begun_) begin(); apply(settings); }
void F3SPI::endTransaction(void) {}

static uint8_t rev8(uint8_t b) { b = (b & 0xF0) >> 4 | (b & 0x0F) << 4; b = (b & 0xCC) >> 2 | (b & 0x33) << 2; return (b & 0xAA) >> 1 | (b & 0x55) << 1; }

/* Send count bytes and receive count bytes in place. A buffer in flash is sent but not written back. */
static void spi_xfer(uint8_t *buf, size_t count, bool lsb)
{
  if (!sh || !count) return;
  const bool writeback = (uintptr_t)buf >= 0x20000000UL;
  static uint8_t tx[64], rx[64];
  while (count) {
    size_t n = count > sizeof tx ? sizeof tx : count;
    for (size_t i = 0; i < n; i++) tx[i] = lsb ? rev8(buf[i]) : buf[i];
    SPI_Transaction t = {};
    t.count = n; t.txBuf = tx; t.rxBuf = rx;
    SPI_transfer(sh, &t);
    if (writeback) for (size_t i = 0; i < n; i++) buf[i] = lsb ? rev8(rx[i]) : rx[i];
    buf += n; count -= n;
  }
}
uint8_t F3SPI::transfer(uint8_t data) { if (!haveCurrent_) begin(); spi_xfer(&data, 1, current_.getBitOrder() == LSBFIRST); return data; }
uint16_t F3SPI::transfer16(uint16_t data)
{
  if (!haveCurrent_) begin();
  bool lsb = current_.getBitOrder() == LSBFIRST;
  uint8_t b[2] = { (uint8_t)(data >> 8), (uint8_t)data };
  if (lsb) { b[0] = (uint8_t)data; b[1] = (uint8_t)(data >> 8); }
  spi_xfer(b, 2, lsb);
  return lsb ? (uint16_t)(b[0] | (b[1] << 8)) : (uint16_t)((b[0] << 8) | b[1]);
}
void F3SPI::transfer(void *buf, size_t count) { if (!haveCurrent_) begin(); spi_xfer((uint8_t *)buf, count, current_.getBitOrder() == LSBFIRST); }
void F3SPI::usingInterrupt(int) {}
void F3SPI::notUsingInterrupt(int) {}
extern "C" void core_unsupported(const char *);
void F3SPI::attachInterrupt() { core_unsupported("SPI.attachInterrupt (target mode)"); }
void F3SPI::detachInterrupt() {}

#include "Wire.h"
extern "C" {
#include <ti/drivers/I2C.h>
}
#include "ti_drivers_config.h"
TwoWire Wire;
static I2C_Handle h;
#define TIMEOUT_US 25000UL

bool TwoWire::open_()
{
  if (h) I2C_close(h);
  I2C_Params p;
  I2C_Params_init(&p);
  p.bitRate = hz_ >= 1000000 ? I2C_1000kHz : hz_ >= 400000 ? I2C_400kHz : I2C_100kHz;
  p.transferMode = I2C_MODE_BLOCKING;
  h = I2C_open(CONFIG_I2C_0, &p);
  begun_ = h != 0;
  return begun_;
}
void TwoWire::begin() { open_(); }
void TwoWire::end() { if (h) { I2C_close(h); h = 0; } begun_ = false; }
void TwoWire::setClock(uint32_t hz) { hz_ = hz; if (begun_) open_(); }   /* the driver offers 100 kHz, 400 kHz and 1 MHz; other values round down to one of those */
void TwoWire::beginTransmission(uint8_t address) { sendPending_(); addr_ = address; txLen_ = 0; overflow_ = false; }
size_t TwoWire::write(uint8_t b) { if (txLen_ >= BUFFER_LENGTH) { overflow_ = true; return 0; } tx_[txLen_++] = b; return 1; }
size_t TwoWire::write(const uint8_t *d, size_t n) { size_t k = 0; while (k < n && write(d[k])) k++; return k; }

static uint8_t arduino_status(int status)
{
  switch (status) {
  case I2C_STATUS_SUCCESS:   return 0;
  case I2C_STATUS_ADDR_NACK: return 2;
  case I2C_STATUS_DATA_NACK: return 3;
  case I2C_STATUS_TIMEOUT:   return 5;
  default:                   return 4;
  }
}
uint8_t TwoWire::sendPending_()   /* a held write that no read followed: send it now with a stop */
{
  if (!pending_) return 0;
  pending_ = false;
  I2C_Transaction t = {};
  t.targetAddress = addr_; t.writeBuf = tx_; t.writeCount = txLen_;
  I2C_transferTimeout(h, &t, TIMEOUT_US / 10);   /* timeout is in ClockP ticks of 10 us */
  return arduino_status(t.status);
}
uint8_t TwoWire::endTransmission(bool stop)
{
  if (!begun_) begin();
  if (!h) return 4;
  if (overflow_) return 1;
  if (!stop && txLen_ > 0) { pending_ = true; return 0; }
  I2C_Transaction t = {};
  t.targetAddress = addr_; t.writeBuf = tx_; t.writeCount = txLen_;
  /* a transaction with nothing to write and nothing to read is an address probe */
  if (txLen_ == 0) { t.readBuf = rx_; t.readCount = 1; }
  I2C_transferTimeout(h, &t, TIMEOUT_US / 10);
  return arduino_status(t.status);
}
size_t TwoWire::requestFrom(uint8_t address, size_t len, bool stop)
{
  (void)stop;   /* the driver always ends a transaction with a stop */
  if (!begun_) begin();
  rxLen_ = rxPos_ = 0;
  if (!h || !len) { pending_ = false; return 0; }
  if (len > BUFFER_LENGTH) len = BUFFER_LENGTH;
  I2C_Transaction t = {};
  t.targetAddress = address; t.readBuf = rx_; t.readCount = len;
  if (pending_ && addr_ == address) { t.writeBuf = tx_; t.writeCount = txLen_; }
  else sendPending_();
  pending_ = false;
  I2C_transferTimeout(h, &t, TIMEOUT_US / 10);
  if (t.status == I2C_STATUS_SUCCESS) rxLen_ = len;
  return rxLen_;
}

/* requestFrom with an internal (register) address: up to three address bytes, most significant first, written without a
   stop, then the read starts with a repeated start (the behaviour of ArduinoCore-AVR and -SAMD). */
size_t TwoWire::requestFrom(uint8_t address, size_t len, uint32_t iaddress, uint8_t isize, bool stop)
{
  if (isize > 0) {
    if (isize > 3) isize = 3;
    beginTransmission(address);
    while (isize-- > 0) write((uint8_t)(iaddress >> (isize * 8)));
    if (endTransmission(false) != 0) { rxLen_ = rxPos_ = 0; return 0; }
  }
  return requestFrom(address, len, stop);
}

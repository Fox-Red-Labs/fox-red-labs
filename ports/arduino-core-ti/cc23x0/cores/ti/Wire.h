/* Wire (I2C controller) on TI's I2C driver instance 0: SCL DIO24, SDA DIO0 (BoosterPack header pins 9 and 10).
   Controller mode only: begin(address), onReceive and onRequest are accepted and do nothing. The board has no I2C
   pull-ups, so add them on the bus. endTransmission(false) holds the write and sends it with the next requestFrom as one
   repeated-start transaction. */
#ifndef WIRE_H
#define WIRE_H
#include "Arduino.h"
#define BUFFER_LENGTH 32
#define WIRE_HAS_END 1

class TwoWire : public Stream {
public:
  void begin();
  void begin(uint8_t) { begin(); }
  void begin(int a) { begin(); (void)a; }
  void end();
  void setClock(uint32_t hz);
  void setWireTimeout(uint32_t = 25000, bool = false) {}
  void beginTransmission(uint8_t address);
  void beginTransmission(int address) { beginTransmission((uint8_t)address); }
  uint8_t endTransmission(bool stopBit);
  uint8_t endTransmission(void) { return endTransmission(true); }
  size_t requestFrom(uint8_t address, size_t len, bool stopBit);
  size_t requestFrom(uint8_t address, size_t len) { return requestFrom(address, len, true); }
  uint8_t requestFrom(uint8_t address, uint8_t len, uint8_t stopBit) { return (uint8_t)requestFrom(address, (size_t)len, stopBit != 0); }
  uint8_t requestFrom(uint8_t address, uint8_t len) { return (uint8_t)requestFrom(address, (size_t)len, true); }
  uint8_t requestFrom(int address, int len, int stopBit) { return (uint8_t)requestFrom((uint8_t)address, (size_t)len, stopBit != 0); }
  uint8_t requestFrom(int address, int len) { return (uint8_t)requestFrom((uint8_t)address, (size_t)len, true); }
  size_t write(uint8_t b) override;
  size_t write(const uint8_t *data, size_t len) override;
  using Print::write;
  int available(void) override { return rxLen_ - rxPos_; }
  int read(void) override { return rxPos_ < rxLen_ ? rx_[rxPos_++] : -1; }
  int peek(void) override { return rxPos_ < rxLen_ ? rx_[rxPos_] : -1; }
  void flush(void) override {}
  void onReceive(void (*)(int)) {}
  void onRequest(void (*)(void)) {}
private:
  bool open_();
  uint8_t sendPending_();
  bool begun_ = false;
  uint32_t hz_ = 100000;
  uint8_t addr_ = 0;
  uint8_t tx_[BUFFER_LENGTH], rx_[BUFFER_LENGTH];
  uint8_t txLen_ = 0, rxLen_ = 0, rxPos_ = 0;
  bool overflow_ = false, pending_ = false;
};
extern TwoWire Wire;
#endif

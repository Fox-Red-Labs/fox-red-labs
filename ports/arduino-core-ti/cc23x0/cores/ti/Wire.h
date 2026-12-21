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
  /* ESP32-style begin(sda, scl[, hz]) and arduino-pico style setSDA/setSCL: the pins of this port are fixed (see
     pins_arduino.h), so these return true only for those pins. begin(sda, scl) does not start the bus for any other pair. */
  bool begin(int sda, int scl, uint32_t hz = 0) { if (!setSDA(sda) || !setSCL(scl)) return false; begin(); if (hz) setClock(hz); return true; }
  bool setSDA(int pin) { return pin == PIN_WIRE_SDA; }
  bool setSCL(int pin) { return pin == PIN_WIRE_SCL; }
  void end();
  void setClock(uint32_t hz);
  void setWireTimeout(uint32_t = 25000, bool = false) {}
  void beginTransmission(uint8_t address);
  void beginTransmission(int address) { beginTransmission((uint8_t)address); }
  uint8_t endTransmission(bool stopBit);
  uint8_t endTransmission(void) { return endTransmission(true); }
  /* The same two requestFrom calls as ArduinoCore-SAMD and arduino-pico, plus SAMD's five-argument form that sends an
     internal (register) address first. A single pair takes any integer argument types without an ambiguity; an AVR-style
     set of (int, int) and (uint8_t, uint8_t) overloads does not. */
  size_t requestFrom(uint8_t address, size_t len, bool stopBit);
  size_t requestFrom(uint8_t address, size_t len) { return requestFrom(address, len, true); }
  size_t requestFrom(uint8_t address, size_t len, uint32_t iaddress, uint8_t isize, bool stopBit);
  size_t write(uint8_t b) override;
  size_t write(const uint8_t *data, size_t len) override;
  using Print::write;
  /* write(0) and write(0x00) have type int: without these the call is ambiguous between write(uint8_t) and
     Print::write(const char *), because 0 is also a null pointer. The same four overloads are in the ESP32 and
     arduino-pico Wire classes. */
  inline size_t write(unsigned long n) { return write((uint8_t)n); }
  inline size_t write(long n) { return write((uint8_t)n); }
  inline size_t write(unsigned int n) { return write((uint8_t)n); }
  inline size_t write(int n) { return write((uint8_t)n); }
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

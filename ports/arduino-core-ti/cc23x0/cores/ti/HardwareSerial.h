#ifndef HARDWARESERIAL_H
#define HARDWARESERIAL_H
#include "api/HardwareSerial.h"

/* Serial on UART2 driver instance 0 (DIO20 TX, DIO22 RX): the XDS110 backchannel. Interrupt-driven receive into the
   driver's ring buffer (128 bytes), blocking transmit through a 64-byte ring. */
class UartSerial : public arduino::HardwareSerial {
public:
  void begin(unsigned long baud) override;
  void begin(unsigned long baud, uint16_t config) override;   /* SERIAL_8N1 .. SERIAL_8O2, 5 to 8 bits (5 and 6 bits are not supported by the driver and become 8) */
  void end() override;
  int available(void) override;
  int peek(void) override;
  int read(void) override;
  void flush(void) override;                                   /* waits until the last bit has left */
  size_t write(uint8_t) override;
  size_t write(const uint8_t *buf, size_t n) override;
  using Print::write;
  /* int-typed literals: see Wire.h */
  inline size_t write(unsigned long n) { return write((uint8_t)n); }
  inline size_t write(long n) { return write((uint8_t)n); }
  inline size_t write(unsigned int n) { return write((uint8_t)n); }
  inline size_t write(int n) { return write((uint8_t)n); }
  /* Formatted output, as on the ESP32 and arduino-pico Serial: returns the number of characters, or a negative number
     when the format fails. The text is built in a 64 byte buffer, or in malloc'd memory when it is longer. */
  int printf(const char *format, ...) __attribute__((format(printf, 2, 3)));
  operator bool() override { return true; }
private:
  int peeked_ = -1;
};
extern UartSerial Serial;
#endif

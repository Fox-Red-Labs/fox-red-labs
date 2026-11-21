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
  operator bool() override { return true; }
private:
  int peeked_ = -1;
};
extern UartSerial Serial;
#endif

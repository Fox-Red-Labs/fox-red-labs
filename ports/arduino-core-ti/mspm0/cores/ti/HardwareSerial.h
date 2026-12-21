#ifndef HARDWARESERIAL_H
#define HARDWARESERIAL_H
#include "api/HardwareSerial.h"

/* Serial on UART0 (PA10 TX, PA11 RX): the XDS110 backchannel. Serial1 on UART1 (PA8 TX, PA9 RX): BoosterPack J1 pins 4 and 3.
 * Serial2 on UART2 (PB17 TX, PB18 RX): header pins 18 and 25. Serial3 on UART3 (PB12 TX, PB13 RX): header pins 19 and 35.
 * The chip has four UARTs and all four are declared. Serial2 and Serial3 cost no RAM or flash unless a sketch uses them.
 * Polled transmit, interrupt receive into a ring. */
class UartSerial : public arduino::HardwareSerial {
public:
  UartSerial(int n) : n(n) {}
  void begin(unsigned long baud) override;
  void begin(unsigned long baud, uint16_t config) override;   /* SERIAL_8N1 .. SERIAL_8O2, 5 to 8 bits */
  void end() override;
  int available(void) override;
  int peek(void) override;
  int read(void) override;
  void flush(void) override;                                   /* waits until the last bit has left */
  size_t write(uint8_t) override;                              /* blocks while the transmitter is full */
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
  void _isr(void);
private:
  const int n;                                                 /* 0 to 3: UART0 to UART3 */
  static const uint16_t RXSIZE = 128;
  volatile uint16_t head = 0, tail = 0;
  volatile uint8_t buf[RXSIZE];
};
extern UartSerial Serial;
extern UartSerial Serial1;
extern UartSerial Serial2;   /* defined in HardwareSerial2.cpp, linked only when used */
extern UartSerial Serial3;   /* defined in HardwareSerial3.cpp */
#endif

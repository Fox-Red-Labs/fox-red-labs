/* SoftwareSerial for the Fox Red Labs MSPM0 and CC2340R5 Arduino cores: a UART on any two GPIO pins, bit-banged.
 * Written for these cores (not copied from ArduinoCore-AVR, whose SoftwareSerial is LGPL and AVR-specific). The class
 * and its calls are the ones ArduinoCore-AVR's SoftwareSerial has, which libraries code against:
 *   SoftwareSerial(rx, tx, inverse_logic = false), begin(baud), listen(), isListening(), stopListening(), overflow(),
 *   available(), read(), peek(), write(), flush(), end(), operator bool().
 *
 * How it works. Transmit: interrupts are held off for the whole byte and each bit edge is placed against a cycle (MSPM0)
 * or microsecond (CC2340R5) clock. Receive: a falling-edge pin interrupt on the receive pin (rising edge with inverse
 * logic) starts the byte; the handler waits to the middle of the start bit, checks the line is still low, then samples
 * the eight data bits and the stop bit at their middles, with interrupts held off, and puts the byte in a 64 byte ring.
 * A byte whose stop bit is not idle is dropped.
 *
 * Limits, which follow from that:
 *  - 8 data bits, no parity, 1 stop bit only. begin() with another SERIAL_ config, or a baud outside 1200 to 57600,
 *    does not start the port: write() returns 0 and operator bool() is false.
 *  - Designed for 9600 to 38400 baud. At 57600 a bit is 17 us (555 cycles on the MSPM0, 833 on the CC2340R5) and the
 *    interrupt entry delay is a large part of it; it is allowed, not promised. For 115200 use a hardware port.
 *  - Interrupts are off for 10 bit times per byte sent or received (1.04 ms at 9600), so other interrupts wait that
 *    long. millis() and micros() do not lose time (MSPM0: core_spin_end() credits SysTick; CC2340R5: its timer keeps
 *    running), but a pin interrupt on another pin during a byte is delayed and an edge pair inside the window is lost.
 *  - Only one SoftwareSerial listens at a time, as on AVR: listen() or begin() on one stops the one before it.
 *    Sending works on every instance whether it listens or not.
 *  - Nothing here has run on a board. It builds. See ports/arduino-core-ti/README.md, "Needs a board run". */
#ifndef SOFTWARESERIAL_H
#define SOFTWARESERIAL_H
#include <Arduino.h>

class SoftwareSerial : public Stream {
public:
  SoftwareSerial(int8_t receivePin, int8_t transmitPin, bool inverse_logic = false);
  ~SoftwareSerial();
  void begin(long speed);
  void begin(long speed, uint16_t config);
  bool listen();
  void end();
  bool isListening() { return active_ == this; }
  bool stopListening();
  bool overflow() { bool o = overflow_; overflow_ = false; return o; }
  int peek() override;
  size_t write(uint8_t byte) override;
  using Print::write;
  /* int-typed literals: see Wire.h in the core */
  inline size_t write(unsigned long n) { return write((uint8_t)n); }
  inline size_t write(long n) { return write((uint8_t)n); }
  inline size_t write(unsigned int n) { return write((uint8_t)n); }
  inline size_t write(int n) { return write((uint8_t)n); }
  int read() override;
  int available() override;
  void flush() override {}     /* transmit is not buffered: write() returns after the stop bit */
  operator bool() { return started_; }

  static const long kMinBaud = 1200, kMaxBaud = 57600;
  static const uint8_t kBufSize = 64;

private:
  static void rxEdge_(void *self);
  void receive_();
  static SoftwareSerial *active_;
  int8_t rx_, tx_;
  bool inverse_, started_ = false, overflow_ = false;
  uint32_t baud_ = 0;
  uint32_t txEdge_[11];     /* start of bit i, in clock units after the start bit begins; 10 is the end of the stop bit */
  uint32_t rxSample_[10];   /* middle of the start bit (0), eight data bits (1..8) and the stop bit (9) */
  volatile uint8_t head_ = 0, tail_ = 0;
  volatile uint8_t buf_[kBufSize];
};
#endif

/* SoftwareSerial: see SoftwareSerial.h. Same file in the MSPM0 and the CC2340R5 package; only the clock differs. */
#include "SoftwareSerial.h"

#if defined(ARDUINO_ARCH_MSPM0)
#include <core_spin.h>
/* clock: CPU cycles from SysTick, with the lost-millisecond bookkeeping of core_spin_end() */
static const uint32_t kClockHz = F_CPU;
struct Spin {
  core_spin_t s;
  void begin() { core_spin_begin(&s); }
  uint32_t now() { return core_spin_cycles(&s); }
  void end() { core_spin_end(&s); }
};
#elif defined(ARDUINO_ARCH_CC23X0)
/* clock: the 1 us system timer, which keeps counting with interrupts off */
static const uint32_t kClockHz = 1000000UL;
struct Spin {
  uint32_t t0;
  void begin() { t0 = (uint32_t)micros(); }
  uint32_t now() { return (uint32_t)micros() - t0; }
  void end() {}
};
#else
#error "SoftwareSerial is written for the Fox Red Labs MSPM0 and CC2340R5 cores"
#endif

static inline uint32_t irqSave() { uint32_t p; __asm volatile("mrs %0, primask\n cpsid i" : "=r"(p) :: "memory"); return p; }
static inline void irqRestore(uint32_t p) { if (!p) __asm volatile("cpsie i" ::: "memory"); }

SoftwareSerial *SoftwareSerial::active_ = 0;

SoftwareSerial::SoftwareSerial(int8_t receivePin, int8_t transmitPin, bool inverse_logic)
  : rx_(receivePin), tx_(transmitPin), inverse_(inverse_logic) {}
SoftwareSerial::~SoftwareSerial() { end(); }

void SoftwareSerial::begin(long speed) { begin(speed, SERIAL_8N1); }
void SoftwareSerial::begin(long speed, uint16_t config)
{
  end();
  if (config != SERIAL_8N1 || speed < kMinBaud || speed > kMaxBaud) return;
  baud_ = (uint32_t)speed;
  /* edges are computed from the bit count, not by adding a rounded bit time, so a byte does not drift */
  for (int i = 0; i <= 10; i++) txEdge_[i] = (uint32_t)(((uint32_t)i * kClockHz) / baud_);
  for (int i = 0; i <= 9; i++) rxSample_[i] = (uint32_t)(((uint32_t)(2 * i + 1) * kClockHz) / (2 * baud_));
  if (tx_ >= 0) { pinMode(tx_, OUTPUT); digitalWrite(tx_, inverse_ ? LOW : HIGH); }   /* idle */
  if (rx_ >= 0) pinMode(rx_, inverse_ ? INPUT : INPUT_PULLUP);
  started_ = true;
  listen();
}
void SoftwareSerial::end()
{
  stopListening();
  started_ = false;
}
bool SoftwareSerial::listen()
{
  if (!started_ || rx_ < 0) return false;
  if (active_ == this) return false;
  if (active_) active_->stopListening();
  head_ = tail_ = 0;
  overflow_ = false;
  active_ = this;
  attachInterruptParam(rx_, rxEdge_, inverse_ ? RISING : FALLING, this);
  return true;
}
bool SoftwareSerial::stopListening()
{
  if (active_ != this) return false;
  detachInterrupt(rx_);
  active_ = 0;
  return true;
}

void SoftwareSerial::rxEdge_(void *self) { ((SoftwareSerial *)self)->receive_(); }
void SoftwareSerial::receive_()
{
  const PinStatus startLevel = inverse_ ? HIGH : LOW;
  if (digitalRead(rx_) != startLevel) return;           /* an edge left over from the data bits of the byte before */
  uint32_t pm = irqSave();
  Spin sp;
  sp.begin();
  while (sp.now() < rxSample_[0]) {}
  bool ok = digitalRead(rx_) == startLevel;             /* a glitch ends before the middle of the start bit */
  uint8_t value = 0;
  if (ok) {
    for (int k = 0; k < 8; k++) {
      while (sp.now() < rxSample_[1 + k]) {}
      bool level = digitalRead(rx_) == HIGH;
      if (inverse_) level = !level;
      if (level) value |= (uint8_t)(1u << k);
    }
    while (sp.now() < rxSample_[9]) {}
    ok = digitalRead(rx_) == (inverse_ ? LOW : HIGH);    /* the stop bit must be idle */
  }
  sp.end();
  irqRestore(pm);
  if (!ok) return;
  uint8_t next = (uint8_t)((head_ + 1) % kBufSize);
  if (next == tail_) { overflow_ = true; return; }      /* ring full: the byte is lost, overflow() says so */
  buf_[head_] = value;
  head_ = next;
}

int SoftwareSerial::available() { return (kBufSize + head_ - tail_) % kBufSize; }
int SoftwareSerial::peek() { return head_ == tail_ ? -1 : buf_[tail_]; }
int SoftwareSerial::read()
{
  if (head_ == tail_) return -1;
  uint8_t c = buf_[tail_];
  tail_ = (uint8_t)((tail_ + 1) % kBufSize);
  return c;
}

size_t SoftwareSerial::write(uint8_t b)
{
  if (!started_ || tx_ < 0) return 0;
  const PinStatus one = inverse_ ? LOW : HIGH, zero = inverse_ ? HIGH : LOW;
  uint32_t pm = irqSave();
  Spin sp;
  sp.begin();
  digitalWrite(tx_, zero);                               /* start bit */
  while (sp.now() < txEdge_[1]) {}
  for (int k = 0; k < 8; k++) {
    digitalWrite(tx_, (b >> k) & 1 ? one : zero);        /* least significant bit first */
    while (sp.now() < txEdge_[2 + k]) {}
  }
  digitalWrite(tx_, one);                                /* stop bit, held for a full bit time */
  while (sp.now() < txEdge_[10]) {}
  sp.end();
  irqRestore(pm);
  return 1;
}

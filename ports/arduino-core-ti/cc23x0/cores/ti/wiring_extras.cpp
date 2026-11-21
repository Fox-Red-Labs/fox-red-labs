/* pulseIn, pulseInLong, shiftIn, shiftOut, strnlen: what AVR-era Arduino libraries call and ArduinoCore-API leaves to the core.
   tone() is not done on this core (no free timer driver wired up). */
#include "Arduino.h"

/* strnlen: declared by no header in TI's libc (PubSubClient uses it) */
extern "C" size_t strnlen(const char *s, size_t n) __attribute__((weak));
extern "C" size_t strnlen(const char *s, size_t n) { size_t i = 0; while (i < n && s[i]) i++; return i; }

/* ---------- pulse width, timed with micros(): about 2 us resolution ---------- */
unsigned long pulseIn(uint8_t pin, uint8_t state, unsigned long timeout)
{
  uint32_t start = micros();
  while (digitalRead(pin) == state) if (micros() - start > timeout) return 0;      /* wait out a pulse in progress */
  while (digitalRead(pin) != state) if (micros() - start > timeout) return 0;      /* wait for the start */
  uint32_t t0 = micros();
  while (digitalRead(pin) == state) if (micros() - start > timeout) return 0;
  return micros() - t0;
}
unsigned long pulseInLong(uint8_t pin, uint8_t state, unsigned long timeout) { return pulseIn(pin, state, timeout); }

/* ---------- shift ---------- */
uint8_t shiftIn(pin_size_t dataPin, pin_size_t clockPin, BitOrder bitOrder)
{
  uint8_t value = 0;
  for (uint8_t i = 0; i < 8; ++i) {
    digitalWrite(clockPin, HIGH);
    if (bitOrder == LSBFIRST) value |= digitalRead(dataPin) << i;
    else value |= digitalRead(dataPin) << (7 - i);
    digitalWrite(clockPin, LOW);
  }
  return value;
}
void shiftOut(pin_size_t dataPin, pin_size_t clockPin, BitOrder bitOrder, uint8_t val)
{
  for (uint8_t i = 0; i < 8; i++) {
    digitalWrite(dataPin, (bitOrder == LSBFIRST ? !!(val & (1 << i)) : !!(val & (1 << (7 - i)))) ? HIGH : LOW);
    digitalWrite(clockPin, HIGH);
    digitalWrite(clockPin, LOW);
  }
}


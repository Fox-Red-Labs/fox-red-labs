/* tone, noTone, pulseIn, pulseInLong, shiftIn, shiftOut, strnlen: what AVR-era Arduino libraries call and ArduinoCore-API
   leaves to the core. */
#include "Arduino.h"

/* ---------- tone: a 50 percent duty square wave from the pin's PWM timer ----------
   Only the four PWM pins (DIO14, DIO15, DIO11, DIO21) have a timer output; a tone on any other pin stops at a
   breakpoint, as a pin interrupt on LOW does, rather than make no sound. 46 Hz to 100 kHz (the same range as
   analogWriteFrequency). One tone at a time, as on an AVR. A tone with a duration is switched off by
   core_tone_poll(), which yield() runs: delay() and the end of every loop() call it, so a sketch that blocks for
   longer than the duration without calling either keeps the tone on until it does. */
extern "C" void core_bad_pin(uint32_t pin);
extern "C" void core_unsupported(const char *what);
static uint8_t tone_pin = 255;
static uint32_t tone_start_us, tone_len_us;     /* tone_len_us 0: until noTone */
void tone(uint8_t pin, unsigned int frequency, unsigned long duration)
{
  if (pin >= NUM_DIGITAL_PINS) core_bad_pin(pin);
  if (frequency < 46 || frequency > 100000) { noTone(pin); return; }
  if (tone_pin != 255 && tone_pin != pin) noTone(tone_pin);
  uint32_t period_us = 1000000UL / frequency;
  if (!core_pwm_pulse_us(pin, period_us, period_us / 2)) core_unsupported("tone: pin has no PWM timer");
  tone_pin = pin;
  tone_start_us = micros();
  tone_len_us = duration ? (uint32_t)(duration * 1000UL) : 0;
}
void noTone(uint8_t pin)
{
  if (tone_pin == 255 || tone_pin != pin) return;
  core_pwm_stop(pin);
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
  tone_pin = 255;
}
extern "C" void core_tone_poll(void)
{
  if (tone_pin != 255 && tone_len_us && (uint32_t)(micros() - tone_start_us) >= tone_len_us) noTone(tone_pin);
}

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


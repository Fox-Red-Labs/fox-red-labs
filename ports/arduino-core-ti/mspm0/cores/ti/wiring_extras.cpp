/* tone, noTone, pulseIn, pulseInLong, shiftIn, shiftOut, dtostrf: what AVR-era Arduino libraries call and
   ArduinoCore-API leaves to the core. */
#include "Arduino.h"
#include "pins.h"

/* ---------- tone: TIMA0 interrupts at twice the frequency and toggles the pin; one tone at a time ---------- */
static volatile uint8_t tone_pin = 255;
static volatile uint32_t tone_halves;      /* half periods left; 0xFFFFFFFF = until noTone */
extern "C" void (*core_timer_cb)(void);   /* HardwareTimer's callback, same timer */
extern "C" void TIMA0_IRQHandler(void)
{
  DL_Timer_clearInterruptStatus(TIMA0, DL_TIMER_INTERRUPT_ZERO_EVENT);
  if (core_timer_cb) { core_timer_cb(); return; }
  uint8_t p = tone_pin;
  if (p == 255) return;
  DL_GPIO_togglePins(pin_port(p), pin_mask(p));
  if (tone_halves != 0xFFFFFFFFUL && --tone_halves == 0) {
    DL_Timer_stopCounter(TIMA0);
    DL_GPIO_clearPins(pin_port(p), pin_mask(p));
    tone_pin = 255;
  }
}
void tone(uint8_t pin, unsigned int frequency, unsigned long duration)
{
  if (pin >= NUM_DIGITAL_PINS) core_bad_pin(pin);
  if (frequency < 16) { noTone(pin); return; }               /* 1 MHz / 16 bits: 16 Hz is the floor */
  static const DL_Timer_ClockConfig clk = { DL_TIMER_CLOCK_BUSCLK, DL_TIMER_CLOCK_DIVIDE_1, 31 };   /* 1 MHz */
  DL_Timer_TimerConfig cfg = {};
  uint32_t half_us = 500000UL / frequency;
  if (half_us < 2) half_us = 2;                              /* 250 kHz at most */
  noTone(tone_pin == 255 ? pin : tone_pin);
  pinMode(pin, OUTPUT);
  digitalWrite(pin, LOW);
  cfg.period = half_us - 1;
  cfg.timerMode = DL_TIMER_TIMER_MODE_PERIODIC;
  cfg.startTimer = DL_TIMER_STOP;
  DL_Timer_reset(TIMA0);
  DL_Timer_enablePower(TIMA0);
  delay_cycles(32);
  DL_Timer_setClockConfig(TIMA0, (DL_Timer_ClockConfig *)&clk);
  DL_Timer_initTimerMode(TIMA0, &cfg);
  tone_halves = duration ? (uint32_t)(((uint64_t)duration * 1000ULL * 2ULL * frequency) / 1000000ULL) : 0xFFFFFFFFUL;
  if (duration && tone_halves == 0) tone_halves = 1;
  tone_pin = pin;
  DL_Timer_clearInterruptStatus(TIMA0, DL_TIMER_INTERRUPT_ZERO_EVENT);
  DL_Timer_enableInterrupt(TIMA0, DL_TIMER_INTERRUPT_ZERO_EVENT);
  DL_Timer_enableClock(TIMA0);
  NVIC_EnableIRQ(TIMA0_INT_IRQn);
  DL_Timer_startCounter(TIMA0);
}
void noTone(uint8_t pin)
{
  if (tone_pin == 255) return;
  NVIC_DisableIRQ(TIMA0_INT_IRQn);
  DL_Timer_stopCounter(TIMA0);
  uint8_t p = tone_pin;
  tone_pin = 255;
  DL_GPIO_clearPins(pin_port(p), pin_mask(p));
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


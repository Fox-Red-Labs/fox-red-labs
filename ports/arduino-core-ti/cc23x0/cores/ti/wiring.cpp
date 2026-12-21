/* GPIO, time and GPIO interrupts for the Arduino core on the LP-EM-CC2340R5, on TI's GPIO driver and NoRTOS.
   The driver's pin table (DIO0 to DIO25, index = DIO number) comes from the SysConfig output in the variant folder. */
#include "Arduino.h"
#include <stdlib.h>
extern "C" {
#include <ti/drivers/GPIO.h>
#include <ti/devices/DeviceFamily.h>
#include DeviceFamily_constructPath(driverlib/systimer.h)
#include DeviceFamily_constructPath(driverlib/ioc.h)
}

volatile uint32_t core_bad_pin_number;
extern "C" void core_bad_pin(uint32_t pin) { core_bad_pin_number = pin; for (;;) __asm volatile("bkpt #0"); }
volatile const char *core_unsupported_what;
extern "C" void core_unsupported(const char *what) { core_unsupported_what = what; for (;;) __asm volatile("bkpt #1"); }

void core_pwm_release(uint32_t pin);   /* wiring_analog.cpp: give a pin back from its timer */

static inline void check_pin(uint32_t pin) { if (pin >= NUM_DIGITAL_PINS || pin == 16 || pin == 17) core_bad_pin(pin); }

/* ---------- time: the SysTimer, 1 us ---------- */
unsigned long micros(void) { return SysTimerGetTime1Us(); }
unsigned long millis(void)
{
  static uint32_t last_us;
  static uint64_t total_us;
  uint32_t primask;
  __asm volatile("mrs %0, primask\n cpsid i" : "=r"(primask) :: "memory");
  uint32_t now = SysTimerGetTime1Us();
  total_us += (uint32_t)(now - last_us);
  last_us = now;
  uint64_t t = total_us;
  if (!primask) __asm volatile("cpsie i" ::: "memory");
  return (unsigned long)(t / 1000);
}
void delayMicroseconds(unsigned int us)
{
  uint32_t s = SysTimerGetTime1Us();
  while ((uint32_t)(SysTimerGetTime1Us() - s) < us) ;
}
extern "C" void yield(void) __attribute__((weak));
extern "C" void core_tone_poll(void);   /* wiring_extras.cpp: ends a tone that has a duration */
extern "C" void yield(void) { core_tone_poll(); }
void delay(unsigned long ms)
{
  uint32_t start = SysTimerGetTime1Us();
  while (ms > 0) {
    yield();
    while (ms > 0 && (uint32_t)(SysTimerGetTime1Us() - start) >= 1000) { ms--; start += 1000; }
  }
}

/* ---------- GPIO ---------- */
static GPIO_PinConfig pin_cfg[NUM_DIGITAL_PINS];   /* what pinMode last set, for attachInterrupt to build on */
static uint32_t out_level;                          /* latch: what digitalWrite last wrote, used when pinMode(OUTPUT) follows */

void pinMode(pin_size_t pin, PinMode mode)
{
  check_pin(pin);
  core_pwm_release(pin);
  GPIO_PinConfig c;
  switch (mode) {
  case INPUT_PULLUP:   c = GPIO_CFG_IN_PU; break;
  case INPUT_PULLDOWN: c = GPIO_CFG_IN_PD; break;
  case OUTPUT:         c = GPIO_CFG_OUT_STD | GPIO_CFG_OUT_STR_MED | ((out_level >> pin) & 1 ? GPIO_CFG_OUT_HIGH : GPIO_CFG_OUT_LOW); break;
  case OUTPUT_OPENDRAIN: c = GPIO_CFG_OUT_OD_NOPULL | GPIO_CFG_OUT_STR_MED | ((out_level >> pin) & 1 ? GPIO_CFG_OUT_HIGH : GPIO_CFG_OUT_LOW); break;
  default:             c = GPIO_CFG_IN_NOPULL; break;
  }
  pin_cfg[pin] = c;
  GPIO_setConfig(pin, c);
}
void digitalWrite(pin_size_t pin, PinStatus status)
{
  check_pin(pin);
  core_pwm_release(pin);
  if (status == LOW) out_level &= ~(1UL << pin); else out_level |= 1UL << pin;
  GPIO_write(pin, status == LOW ? 0 : 1);
}
PinStatus digitalRead(pin_size_t pin)
{
  check_pin(pin);
  return GPIO_read(pin) ? HIGH : LOW;
}

/* ---------- GPIO interrupts (RISING, FALLING, CHANGE) ---------- */
static struct { voidFuncPtrParam fn; void *arg; } isr_tab[NUM_DIGITAL_PINS];
static void plain_call(void *f) { ((voidFuncPtr)f)(); }
static void gpio_isr(uint_least8_t index) { if (isr_tab[index].fn) isr_tab[index].fn(isr_tab[index].arg); }
void attachInterruptParam(pin_size_t pin, voidFuncPtrParam cb, PinStatus mode, void *param)
{
  check_pin(pin);
  if (mode != RISING && mode != FALLING && mode != CHANGE) core_unsupported("attachInterrupt LOW/HIGH");
  GPIO_PinConfig edge = mode == RISING ? GPIO_CFG_IN_INT_RISING : mode == FALLING ? GPIO_CFG_IN_INT_FALLING : GPIO_CFG_IN_INT_BOTH_EDGES;
  GPIO_PinConfig base = pin_cfg[pin];
  if ((base & GPIOLPF3_CFG_PIN_IS_INPUT_INTERNAL) == 0 || base == 0) base = GPIO_CFG_IN_NOPULL;   /* an output or never-configured pin becomes an input */
  GPIO_disableInt(pin);
  isr_tab[pin].fn = cb; isr_tab[pin].arg = param;
  GPIO_setConfig(pin, (base & ~(uint32_t)IOC_CONFIG_EDGE_DETECT_M) | edge);
  GPIO_setCallback(pin, gpio_isr);
  GPIO_clearInt(pin);
  GPIO_enableInt(pin);
}
void attachInterrupt(pin_size_t pin, voidFuncPtr cb, PinStatus mode) { attachInterruptParam(pin, plain_call, mode, (void *)cb); }
void detachInterrupt(pin_size_t pin)
{
  if (pin >= NUM_DIGITAL_PINS) return;
  GPIO_disableInt(pin);
  isr_tab[pin].fn = 0;
}

/* ---------- random ---------- */
long random(long howbig) { return howbig == 0 ? 0 : rand() % howbig; }
long random(long howsmall, long howbig)
{
  if (howsmall >= howbig) return howsmall;
  return random(howbig - howsmall) + howsmall;
}
void randomSeed(unsigned long seed) { if (seed != 0) srand(seed); }

/* ---------- start-up ---------- */
extern "C" void initVariant(void) __attribute__((weak));
extern "C" void initVariant(void) {}
void init(void) { /* Board_init() and NoRTOS_start() already ran in main() */ }

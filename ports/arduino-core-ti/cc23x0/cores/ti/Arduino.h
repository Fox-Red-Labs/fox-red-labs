/* Arduino core for TI SimpleLink Low Power F3 (CC2340R5), Fox Red Labs: the Arduino.h every library includes.
 * The API half (Print, Stream, String, pinMode, ...) is the unmodified ArduinoCore-API.
 * This folder adds what sits below it, on TI's F3 SDK drivers (GPIO, UART2, I2C, SPI, ADC, PWM, NVS) with the NoRTOS kernel. */
#ifndef ARDUINO_H
#define ARDUINO_H

#define ARDUINO 10607
#include "variant.h"
#include "api/ArduinoAPI.h"

#ifdef __cplusplus
using namespace arduino;
#endif

#include <stddef.h>
#ifdef __cplusplus
extern "C" size_t strnlen(const char *, size_t);   /* TI libc declares none; wiring_extras.cpp defines it */
#endif
#include "api/itoa.h"
#include "api/deprecated-avr-comp/avr/dtostrf.h"
#define cli() noInterrupts()
#define sei() interrupts()
#define DEFAULT 0                      /* analogReference(DEFAULT): the ADC reference is fixed */
#define EXTERNAL 1
#define INTERNAL 2
/* Port-register access for libraries with a fast-pin path: one GPIO port, DIO n is bit n */
#define digitalPinToPort(pin)     ((uint8_t)0)
#define digitalPinToBitMask(pin)  (1UL << (pin))
#define portOutputRegister(port)  ((volatile uint32_t *)(0x40023000UL + 0x200UL))   /* GPIO_BASE + GPIO_O_DOUT31_0 */
#define portInputRegister(port)   ((volatile uint32_t *)(0x40023000UL + 0x700UL))    /* GPIO_BASE + GPIO_O_DIN31_0 */

#define interrupts()   __asm volatile("cpsie i" ::: "memory")
#define noInterrupts() __asm volatile("cpsid i" ::: "memory")
#define digitalPinToInterrupt(p) (p)

#define clockCyclesPerMicrosecond() (F_CPU / 1000000UL)
#define clockCyclesToMicroseconds(a) ((a) / clockCyclesPerMicrosecond())
#define microsecondsToClockCycles(a) ((a) * clockCyclesPerMicrosecond())

#ifdef __cplusplus
/* Resolution of analogRead (default 10 bits like an Uno; the ADC converts at 12) and analogWrite (default 8) */
void analogReadResolution(int bits);
void analogWriteResolution(int bits);
void analogWriteFrequency(uint32_t hz);   /* each analogWrite pin has its own timer; this sets the frequency of pins opened afterwards and re-opens the running ones. Default 490 Hz */

/* Servo-style pulses on the four PWM pins: period and high time in microseconds. Returns false for a pin with no PWM output. */
bool core_pwm_pulse_us(uint32_t pin, uint32_t period_us, uint32_t high_us);
void core_pwm_stop(uint32_t pin);

#include "HardwareSerial.h"
#endif
#endif

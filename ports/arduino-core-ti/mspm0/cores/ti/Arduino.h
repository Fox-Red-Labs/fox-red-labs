/* Arduino core for TI MSPM0 (Fox Red Labs): the Arduino.h every library includes.
 * The API half (Print, Stream, String, pinMode, ...) is the unmodified ArduinoCore-API.
 * This folder adds what sits below it, on TI's MSPM0 SDK DriverLib. */
#ifndef ARDUINO_H
#define ARDUINO_H

#define ARDUINO 10607
#include "variant.h"
#include "api/ArduinoAPI.h"

/* Adafruit_NeoPixel calls an external psoc6_show() when this is defined and has no other hook for a core it does not
   know. neopixel.cpp provides it (WS2812 over SPI1 on PB8, or timed GPIO on any other pin). */
#define ARDUINO_ARCH_PSOC6 1

#ifdef __cplusplus
using namespace arduino;
#endif

#include <stddef.h>
#ifdef __cplusplus
extern "C" size_t strnlen(const char *, size_t);   /* TI libc declares none; wiring_extras.cpp defines it */
#endif
#include "api/itoa.h"
#include "api/deprecated-avr-comp/avr/dtostrf.h"
#define STM32F1xx 1                    /* IRremote's receive-timer branch: HardwareTimer.h, on TIMA0 */
#define cli() noInterrupts()
#define sei() interrupts()
#define DEFAULT 0                      /* analogReference(DEFAULT): the ADC reference is fixed at VDDA */
#define EXTERNAL 1
#define INTERNAL 2
#define analogInputToDigitalPin(p) ((p) < NUM_ANALOG_INPUTS ? core_analog_pin[(p)] : (p))
#ifdef __cplusplus
extern "C" {
#endif
extern const uint8_t core_analog_pin[NUM_ANALOG_INPUTS];
#ifdef __cplusplus
}
#endif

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
void analogWriteFrequency(uint32_t hz);   /* all analogWrite pins share the setting; default 490 Hz */

/* Port-register access for libraries with a fast-pin path. Port 0 = GPIOA, 1 = GPIOB. */
extern "C" volatile uint32_t *core_port_out(uint8_t port);
extern "C" volatile uint32_t *core_port_in(uint8_t port);
#define digitalPinToPort(pin)     ((uint8_t)((pin) >> 5))
#define digitalPinToBitMask(pin)  (1UL << ((pin) & 31))
#define portOutputRegister(port)  core_port_out(port)
#define portInputRegister(port)   core_port_in(port)

#include "HardwareSerial.h"
#endif
#endif

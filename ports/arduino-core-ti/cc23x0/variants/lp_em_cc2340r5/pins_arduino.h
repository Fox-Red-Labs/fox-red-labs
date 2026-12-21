/* LP-EM-CC2340R5 pin map for the Fox Red Labs Arduino core. This is the variant's pins_arduino.h, the name libraries
 * include (ArduinoCore-AVR, -ESP32 and arduino-pico keep the same file in the variant folder); variant.h includes it.
 * Arduino pin number = the chip's DIO number (DIO0 to DIO25), so a sketch reads like TI's pinout.
 * DIO16 and DIO17 are the debug port (SWDIO, SWDCK) and are refused; a pin that does not exist (26 and up)
 * stops the program at a breakpoint instead of being ignored.
 * Header pin numbers are the BoosterPack positions from TI's LP-EM-CC2340R5 board file. */
#ifndef PINS_ARDUINO_H
#define PINS_ARDUINO_H
#include <stdint.h>

#define DIO(n) (n)
#define NUM_DIGITAL_PINS 26
#define NUM_ANALOG_INPUTS 5

/* On-board parts */
#define LED_BUILTIN   DIO(15)  /* green LED, active high (close the LED jumpers) */
#define LED_GREEN     DIO(15)
#define LED_RED       DIO(14)  /* red LED, active high */
#define PIN_S1        DIO(10)  /* BTN-1 (left), to ground: use INPUT_PULLUP */
#define PIN_S2        DIO(9)   /* BTN-2 (right), to ground: use INPUT_PULLUP */

/* Analog inputs (ADC channels 2, 3, 4, 6, 8): header pins 27, 26, 25, 24, 23 */
#define PIN_A0 DIO(5)
#define PIN_A1 DIO(2)
#define PIN_A2 DIO(1)
#define PIN_A3 DIO(25)
#define PIN_A4 DIO(23)

/* PWM outputs for analogWrite and Servo (one timer per pin): DIO14, DIO15 (the two LEDs), DIO11 (header pin 18), DIO21 (header pin 37) */

/* Fixed peripheral pins */
#define PIN_SERIAL_TX DIO(20)  /* UART0, XDS110 backchannel; header pin 4 */
#define PIN_SERIAL_RX DIO(22)  /* header pin 3 */
#define PIN_WIRE_SCL  DIO(24)  /* I2C0, header pin 9 */
#define PIN_WIRE_SDA  DIO(0)   /* I2C0, header pin 10 */
#define PIN_SPI_SCK   DIO(18)  /* SPI0, header pin 7 */
#define PIN_SPI_MOSI  DIO(13)  /* header pin 15 */
#define PIN_SPI_MISO  DIO(12)  /* header pin 14 */
#define PIN_SPI_SS    DIO(11)  /* header pin 18: plain GPIO, the sketch drives it */

/* The pin names are typed constants in C++, as in ArduinoCore-SAMD and arduino-pico, so a library can use A1, SS or SCL
   as the name of its own variable. C code gets macros. */
#ifdef __cplusplus
static const uint8_t A0 = PIN_A0;
static const uint8_t A1 = PIN_A1;
static const uint8_t A2 = PIN_A2;
static const uint8_t A3 = PIN_A3;
static const uint8_t A4 = PIN_A4;
/* each name is also a macro for itself, so a library's #ifdef SCK (bb_epaper) sees it */
static const uint8_t SS   = PIN_SPI_SS;
#define SS SS
static const uint8_t MOSI = PIN_SPI_MOSI;
#define MOSI MOSI
static const uint8_t MISO = PIN_SPI_MISO;
#define MISO MISO
static const uint8_t SCK  = PIN_SPI_SCK;
#define SCK SCK
static const uint8_t SDA  = PIN_WIRE_SDA;
#define SDA SDA
static const uint8_t SCL  = PIN_WIRE_SCL;
#define SCL SCL
#else
#define A0 PIN_A0
#define A1 PIN_A1
#define A2 PIN_A2
#define A3 PIN_A3
#define A4 PIN_A4
#define SS   PIN_SPI_SS
#define MOSI PIN_SPI_MOSI
#define MISO PIN_SPI_MISO
#define SCK  PIN_SPI_SCK
#define SDA  PIN_WIRE_SDA
#define SCL  PIN_WIRE_SCL
#endif

/* Hardware serial ports this variant has, as AVR cores announce them */
/* The names AVR and SAMD variants give their serial ports (ArduinoRS485 and others read them): this board has the one port,
   the XDS110 backchannel */
#define SERIAL_PORT_MONITOR       Serial
#define SERIAL_PORT_USBVIRTUAL    Serial
#define SERIAL_PORT_HARDWARE      Serial
#define SERIAL_PORT_HARDWARE_OPEN Serial
#define HAVE_HWSERIAL0 1

#define F_CPU 48000000UL
#define EEPROM_SIZE_BYTES 1024
#endif

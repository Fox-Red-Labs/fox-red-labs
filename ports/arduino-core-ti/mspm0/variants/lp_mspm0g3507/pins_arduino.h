/* LP-MSPM0G3507 pin map for the Fox Red Labs Arduino core. This is the variant's pins_arduino.h, the name libraries
 * include (ArduinoCore-AVR, -ESP32 and arduino-pico keep the same file in the variant folder); variant.h includes it.
 * Arduino pin number = 32 * port + bit: PA0..PA31 are 0..31, PB0..PB27 are 32..59.
 * Use PA(n) and PB(n) so a sketch reads like the schematic. A pin that does not exist
 * (PB28 to PB31, 60 and up) stops the program at a breakpoint instead of being ignored. */
#ifndef PINS_ARDUINO_H
#define PINS_ARDUINO_H
#include <stdint.h>

#define PA(n) (n)
#define PB(n) (32 + (n))
#define NUM_DIGITAL_PINS 60
#define NUM_ANALOG_INPUTS 8

/* On-board parts */
#define LED_BUILTIN   PA(0)    /* LED1, red, active high */
#define LED_RED       PB(26)   /* LED2 red   (RGB LED, active high) */
#define LED_GREEN     PB(27)
#define LED_BLUE      PB(22)
#define PIN_S1        PA(18)   /* S1, active high with the board's pull-down */
#define PIN_S2        PB(21)   /* S2, to ground: use INPUT_PULLUP */

/* Energia's LaunchPad names, so its example sketches build unchanged */
#define RED_LED       LED_RED
#define GREEN_LED     LED_GREEN
#define BLUE_LED      LED_BLUE
#define YELLOW_LED    LED_BUILTIN
#define PUSH1         PIN_S1
#define PUSH2         PIN_S2

/* Analog inputs, ADC0 channel n (PA27 PA26 PA25 PA24 PB25 PB24 PB20 PA22) */
#define PIN_A0 PA(27)
#define PIN_A1 PA(26)
#define PIN_A2 PA(25)
#define PIN_A3 PA(24)
#define PIN_A4 PB(25)
#define PIN_A5 PB(24)
#define PIN_A6 PB(20)
#define PIN_A7 PA(22)

/* Fixed peripheral pins */
#define PIN_SERIAL_TX PA(10)   /* UART0, XDS110 backchannel */
#define PIN_SERIAL_RX PA(11)
#define PIN_SERIAL1_TX PA(8)   /* UART1, BoosterPack J1 pin 4 */
#define PIN_SERIAL1_RX PA(9)   /* UART1, BoosterPack J1 pin 3 */
#define PIN_SERIAL2_TX PB(17)  /* UART2, BoosterPack header pin 18 */
#define PIN_SERIAL2_RX PB(18)  /* UART2, BoosterPack header pin 25 */
#define PIN_SERIAL3_TX PB(12)  /* UART3, BoosterPack header pin 19 */
#define PIN_SERIAL3_RX PB(13)  /* UART3, BoosterPack header pin 35 */
#define PIN_WIRE_SCL  PB(2)    /* I2C1, BoosterPack J1 pin 9 */
#define PIN_WIRE_SDA  PB(3)    /* I2C1, BoosterPack J1 pin 10 */
#define PIN_SPI_SCK   PB(9)    /* SPI1 */
#define PIN_SPI_MOSI  PB(8)
#define PIN_SPI_MISO  PB(7)
#define PIN_SPI_SS    PB(6)    /* plain GPIO, the sketch drives it */

/* The pin names are typed constants in C++, as in ArduinoCore-SAMD and arduino-pico, so a library can use A1, SS or SCL
   as the name of its own variable. C code gets macros. */
#ifdef __cplusplus
static const uint8_t A0 = PIN_A0;
static const uint8_t A1 = PIN_A1;
static const uint8_t A2 = PIN_A2;
static const uint8_t A3 = PIN_A3;
static const uint8_t A4 = PIN_A4;
static const uint8_t A5 = PIN_A5;
static const uint8_t A6 = PIN_A6;
static const uint8_t A7 = PIN_A7;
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
#define A5 PIN_A5
#define A6 PIN_A6
#define A7 PIN_A7
#define SS   PIN_SPI_SS
#define MOSI PIN_SPI_MOSI
#define MISO PIN_SPI_MISO
#define SCK  PIN_SPI_SCK
#define SDA  PIN_WIRE_SDA
#define SCL  PIN_WIRE_SCL
#endif

/* Hardware serial ports this variant has, as AVR cores announce them. UART2 and UART3 are routed to BoosterPack pins
   (header pin numbers from TI's LP-MSPM0G3507 board file in the MSPM0 SDK). */
/* The names AVR and SAMD variants give their serial ports (ArduinoRS485 and others read them): the debug console, and the
   BoosterPack port */
#define SERIAL_PORT_MONITOR       Serial
#define SERIAL_PORT_USBVIRTUAL    Serial
#define SERIAL_PORT_HARDWARE      Serial1
#define SERIAL_PORT_HARDWARE_OPEN Serial1
#define HAVE_HWSERIAL0 1
#define HAVE_HWSERIAL1 1
#define HAVE_HWSERIAL2 1
#define HAVE_HWSERIAL3 1

#define F_CPU 32000000UL
#define EEPROM_FLASH_ADDR 0x0001FC00UL   /* last 1 kB sector; the linker script stops before it */
#define EEPROM_SIZE_BYTES 1024
#endif

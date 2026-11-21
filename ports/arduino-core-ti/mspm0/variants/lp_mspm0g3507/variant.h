/* LP-MSPM0G3507 pin map for the Fox Red Labs Arduino core.
 * Arduino pin number = 32 * port + bit: PA0..PA31 are 0..31, PB0..PB27 are 32..59.
 * Use PA(n) and PB(n) so a sketch reads like the schematic. A pin that does not exist
 * (PB28 to PB31, 60 and up) stops the program at a breakpoint instead of being ignored. */
#ifndef VARIANT_H
#define VARIANT_H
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
#define A0 PA(27)
#define A1 PA(26)
#define A2 PA(25)
#define A3 PA(24)
#define A4 PB(25)
#define A5 PB(24)
#define A6 PB(20)
#define A7 PA(22)

/* Fixed peripheral pins */
#define PIN_SERIAL_TX PA(10)   /* UART0, XDS110 backchannel */
#define PIN_SERIAL_RX PA(11)
#define PIN_SERIAL1_TX PA(8)   /* UART1, BoosterPack J1 pin 4 */
#define PIN_SERIAL1_RX PA(9)   /* UART1, BoosterPack J1 pin 3 */
#define PIN_WIRE_SCL  PB(2)    /* I2C1, BoosterPack J1 pin 9 */
#define PIN_WIRE_SDA  PB(3)    /* I2C1, BoosterPack J1 pin 10 */
#define PIN_SPI_SCK   PB(9)    /* SPI1 */
#define PIN_SPI_MOSI  PB(8)
#define PIN_SPI_MISO  PB(7)
#define PIN_SPI_SS    PB(6)    /* plain GPIO, the sketch drives it */
#define SS            PIN_SPI_SS
#define MOSI          PIN_SPI_MOSI
#define MISO          PIN_SPI_MISO
#define SCK           PIN_SPI_SCK
#define SDA           PIN_WIRE_SDA
#define SCL           PIN_WIRE_SCL

#define F_CPU 32000000UL
#define EEPROM_FLASH_ADDR 0x0001FC00UL   /* last 1 kB sector; the linker script stops before it */
#define EEPROM_SIZE_BYTES 1024
#endif

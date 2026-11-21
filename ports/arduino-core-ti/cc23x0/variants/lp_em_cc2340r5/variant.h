/* LP-EM-CC2340R5 pin map for the Fox Red Labs Arduino core.
 * Arduino pin number = the chip's DIO number (DIO0 to DIO25), so a sketch reads like TI's pinout.
 * DIO16 and DIO17 are the debug port (SWDIO, SWDCK) and are refused; a pin that does not exist (26 and up)
 * stops the program at a breakpoint instead of being ignored.
 * Header pin numbers are the BoosterPack positions from TI's LP-EM-CC2340R5 board file. */
#ifndef VARIANT_H
#define VARIANT_H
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
#define A0 DIO(5)
#define A1 DIO(2)
#define A2 DIO(1)
#define A3 DIO(25)
#define A4 DIO(23)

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
#define SS            PIN_SPI_SS
#define MOSI          PIN_SPI_MOSI
#define MISO          PIN_SPI_MISO
#define SCK           PIN_SPI_SCK
#define SDA           PIN_WIRE_SDA
#define SCL           PIN_WIRE_SCL

#define F_CPU 48000000UL
#define EEPROM_SIZE_BYTES 1024
#endif

/* Compatibility stub: AVR register names do not exist on this core. A library that includes <avr/io.h> only for
   types and macros builds; one that touches PORTB or DDRD does not, and should be using the core's pin calls. */
#ifndef AVR_IO_COMPAT_H
#define AVR_IO_COMPAT_H
#include <Arduino.h>
#include <stdint.h>
#endif

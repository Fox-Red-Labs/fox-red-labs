/* <util/delay.h> for a 32 MHz Cortex-M0+: _delay_ms and _delay_us busy-wait with delay_cycles. */
#ifndef UTIL_DELAY_COMPAT_H
#define UTIL_DELAY_COMPAT_H
#include <Arduino.h>
#define _delay_us(us) delayMicroseconds((unsigned int)(us))
#define _delay_ms(ms) do { unsigned long _n = (unsigned long)(ms); while (_n--) delayMicroseconds(1000); } while (0)
#endif

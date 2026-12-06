/*
  driver.h - grblHAL driver for the TI AM13E230 (Cortex-M33, 200 MHz), LP-AM13E230 LaunchPad

  Part of grblHAL. Licence: GNU GPL version 3 or later, as the grblHAL core.

  Pin map (nothing is wired to these pins; the firmware reads each output back through the GPIO input path):
    STEP X PB3 (J4 pin 40)   Y PB1 (J4 pin 38)   Z PB2 (J4 pin 36)
    DIR  X PB7 (J4 pin 34)   Y PA7 (J4 pin 39)   Z PA2 (J4 pin 37)
    Console UC4: TX PA0, RX PA1 (the probe's backchannel), 115200 8N1
*/

#ifndef __DRIVER_H__
#define __DRIVER_H__

#include <stdint.h>
#include <stdbool.h>

#include "grbl/stream.h"

#define BOARD_NAME "LP-AM13E230"
#define BOARD_URL  "https://www.ti.com/tool/LP-AM13E230"

#define RX_BUFFER_SIZE 1024
#define TX_BUFFER_SIZE 512

const io_stream_t *serialInit (void);
void serialPoll (void);

#endif

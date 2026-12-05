/* The radar image's side of the approach output: TI's presence demo calls approach_frame() once a frame with its point cloud.
 * The decision is approach.c. This file only drives the pin and prints the state change on the console UART.
 * The pin is the demo's LED pad: pad AV (ball J10, GPIO5), the net DCA_LP_HOST_INTR_1, J2 pin 6 (README.md, "The pin"). */
#include <stdint.h>
#include <stdio.h>
#include <drivers/gpio.h>
#include <drivers/uart.h>
#include "ti_drivers_config.h"
#include "ti_drivers_open_close.h"
#include "approach.h"

extern uint32_t gpioBaseAddrLed, pinNumLed;      /* set by the demo's init (motion_detect.c) from GPIO_LED_BASE_ADDR and GPIO_LED_PIN */

static Approach ap;
static uint8_t ready;

static void say(const char *s, int n)
{
    UART_Transaction t; UART_Transaction_init(&t); t.buf = (void *)s; t.count = (uint32_t)n;
    UART_write(gUartHandle[0], &t);
}

/* Called by the demo after its command line is up. The demo's init already drove the pin low, then made it an output. */
void approach_start(void)
{
    approach_init(&ap); ready = 1;
    GPIO_pinWriteLow(gpioBaseAddrLed, pinNumLed);
}

void approach_frame(uint32_t frame, const void *points, uint32_t n)
{
    static char line[48]; int changed = 0;
    if (!ready) { return; }
    int near = approach_step(&ap, frame, (const ApproachPoint *)points, n, &changed);
    if (!changed) { return; }
    if (near) { GPIO_pinWriteHigh(gpioBaseAddrLed, pinNumLed); } else { GPIO_pinWriteLow(gpioBaseAddrLed, pinNumLed); }
#ifndef APPROACH_QUIET
    int len;
    if (near) {
        int dm = (int)(ap.range_m * 10.f + 0.5f);       /* r in tenths of a meter: no float printf on this image */
        len = snprintf(line, sizeof line, "\nnear 1 r=%d.%d\n", dm / 10, dm % 10);
    } else {
        len = snprintf(line, sizeof line, "\nnear 0\n");
    }
    say(line, len);
#endif
}

/* Test application for the MCUboot port: prints its version and a counter once a second on the back-channel UART, and blinks the
 * green LED (version 1) or the blue LED (version 2). APP_VERSION and the filler size are set by build.sh. */
#include <stdint.h>
#include "ti_msp_dl_config.h"

#ifndef APP_VERSION
#define APP_VERSION 1
#endif
#ifndef FILLER_BYTES
#define FILLER_BYTES 0
#endif
/* const data that makes the image (and so the swap) longer; touched so the linker keeps it */
__attribute__((used)) static const uint8_t filler[FILLER_BYTES + 1] = {1, 2, 3};

static void puts_(const char *s) { while (*s) { while (DL_UART_isTXFIFOFull(UART_0_INST)) {} DL_UART_transmitData(UART_0_INST, (uint8_t) *s++); } }
static void dec(uint32_t v) { char b[11]; int i = 10; b[i] = 0; do { b[--i] = (char) ('0' + v % 10); v /= 10; } while (v); puts_(&b[i]); }

int main(void)
{
    SYSCFG_DL_init();
    uint32_t n = 0, sum = 0;
    for (;;) {
        for (uint32_t i = 0; i < FILLER_BYTES; i += 4096) sum += filler[i];
        puts_("APP v"); dec(APP_VERSION); puts_(" tick "); dec(n++); puts_(" fill="); dec(sum & 0xff); puts_("\r\n");
        DL_GPIO_togglePins(GPIO_LEDS_PORT, GPIO_LEDS_LED_GREEN_PIN);
        delay_cycles(160000000u);
    }
}

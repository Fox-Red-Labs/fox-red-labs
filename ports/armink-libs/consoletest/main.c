/* Console-loss test for the LP-MSPM0G3519. After reset: wait START_DELAY_MS, then print a numbered line every 10 ms for 5 s:
 *   N <n>    (n = 0 .. 499, three digits), then one line `END <delay>`, then idle.
 * UART0 on PA10 and PA11 (the probe's serial bridge through J12 and J13), 115200 baud, transmit by polling. SYSOSC 32 MHz, no FCL. */
#include "ti_msp_dl_config.h"
#ifndef START_DELAY_MS
#define START_DELAY_MS 0
#endif
static volatile uint32_t gMs;
void SysTick_Handler(void) { gMs++; }
static void putc_(char c) { DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)c); }
static void puts_(const char* s) { while (*s) putc_(*s++); }
static void putn(uint32_t v, int w) { char b[11]; int n = 0; do { b[n++] = (char)('0' + v % 10U); v /= 10U; } while (v || n < w); while (n) putc_(b[--n]); }
int main(void) {
    SYSCFG_DL_init();
    SysTick_Config(32000U);
    uint32_t t = gMs + START_DELAY_MS;
    while ((int32_t)(gMs - t) < 0) {}
    for (uint32_t n = 0; n < 500U; n++) {
        t = gMs + 10U;
        puts_("N "); putn(n, 3); putc_('\n');
        while ((int32_t)(gMs - t) < 0) {}
    }
    puts_("END "); putn(START_DELAY_MS, 1); putc_('\n');
    for (;;) {}
}

/* Test application for the SCI flash kernel on the LAUNCHXL-F2800137.
 * Runs from flash at 0x80000. Prints one version line a second on SCI-A (GPIO28 RX, GPIO29 TX, 115200 8N1: the probe's serial port)
 * and blinks the LED on GPIO20. Build with -DAPP_ID=A or B, -DAPP_VERSION="1.0.0", -DBLINK_MS=250, optional -DBLOB_WORDS=n (const filler). */
#include <string.h>
#include "driverlib.h"
#include "device.h"

#define STR2(x) #x
#define STR(x) STR2(x)
#ifndef BLOB_WORDS
#define BLOB_WORDS 0
#endif

extern uint16_t RamfuncsLoadStart, RamfuncsLoadSize, RamfuncsRunStart;
#if BLOB_WORDS > 0
/* filler that is part of the image and read once so the linker keeps it (a different value in every word) */
const uint16_t blob[BLOB_WORDS] = { 0 };
#endif

static void putc_(char c)
{
    while (SCI_getTxFIFOStatus(SCIA_BASE) == SCI_FIFO_TX16) {}
    SCI_writeCharNonBlocking(SCIA_BASE, (uint16_t)c);
}
static void puts_(const char *s) { while (*s) putc_(*s++); }
static void putu(unsigned long v)
{
    char b[12]; int n = 0;
    do { b[n++] = (char)('0' + (v % 10)); v /= 10; } while (v);
    while (n) putc_(b[--n]);
}

int main(void)
{
    unsigned long sec = 0, tick = 0;
    memcpy(&RamfuncsRunStart, &RamfuncsLoadStart, (size_t)&RamfuncsLoadSize);
    Device_init();
    Device_initGPIO();
    GPIO_setPinConfig(GPIO_28_SCIA_RX);
    GPIO_setPinConfig(GPIO_29_SCIA_TX);
    GPIO_setDirectionMode(28, GPIO_DIR_MODE_IN);
    GPIO_setDirectionMode(29, GPIO_DIR_MODE_OUT);
    GPIO_setDirectionMode(20, GPIO_DIR_MODE_OUT);
    SCI_performSoftwareReset(SCIA_BASE);
    SCI_setConfig(SCIA_BASE, DEVICE_LSPCLK_FREQ, 115200, (SCI_CONFIG_WLEN_8 | SCI_CONFIG_STOP_ONE | SCI_CONFIG_PAR_NONE));
    SCI_enableFIFO(SCIA_BASE);
    SCI_resetRxFIFO(SCIA_BASE);
    SCI_resetTxFIFO(SCIA_BASE);
    SCI_enableModule(SCIA_BASE);
    SCI_resetChannels(SCIA_BASE);
    puts_("\r\nAPP " STR(APP_ID) " version " APP_VERSION " started\r\n");
    for (;;) {
        DEVICE_DELAY_US(1000L * BLINK_MS);
        GPIO_togglePin(20);
        tick += BLINK_MS;
        if (tick >= 1000) {
            tick = 0; sec++;
            puts_("APP " STR(APP_ID) " version " APP_VERSION " up ");
            putu(sec);
            puts_(" s\r\n");
#if BLOB_WORDS > 0
            if (sec == 1) { unsigned long s = 0; unsigned i; for (i = 0; i < BLOB_WORDS; i++) s += blob[i]; if (s == 0xFFFFFFFFUL) putc_('!'); }
#endif
        }
    }
}

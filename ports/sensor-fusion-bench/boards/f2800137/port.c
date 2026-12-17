/* SPDX-License-Identifier: BSD-3-Clause
 *
 * Sensor-fusion benchmark, LAUNCHXL-F2800137 (C28x with FPU32, 120 MHz SYSCLK). Flash image.
 * Clock: C2000Ware Device_init() (XTAL PLL, DEVICE_SYSCLK_FREQ; checked below to be 120 MHz).
 * Console: SCI-A, GPIO28 RX / GPIO29 TX (the LaunchPad kit's XDS110 back-channel), 115200 8N1, polled. Pins and set-up
 *   taken from ports/bode-c2000/board/main.c.
 * Time: CPU Timer 2, 32 bit, prescale 0, period 0xFFFFFFFF, counting down at SYSCLK (as ports/bode-c2000 uses it).
 *   cycles = 0xFFFFFFFF - count; the difference of two reads is right modulo 2^32.
 * Note: char is 16 bits on the C28x, so sizeof() and fb_state_bytes() count 16-bit words.
 */
#include <stddef.h>
#include <string.h>
#include "driverlib.h"
#include "device.h"
#include "fb_port.h"

typedef char fb_sysclk_is_120mhz[(DEVICE_SYSCLK_FREQ == 120000000UL) ? 1 : -1];

#ifdef _FLASH
extern uint16_t RamfuncsLoadStart, RamfuncsLoadSize, RamfuncsRunStart;
#endif

void fb_port_init(void)
{
#ifdef _FLASH
    memcpy(&RamfuncsRunStart, &RamfuncsLoadStart, (size_t) &RamfuncsLoadSize);
#endif
    Device_init();
    Device_initGPIO();
    GPIO_setPinConfig(GPIO_28_SCIA_RX);
    GPIO_setPinConfig(GPIO_29_SCIA_TX);
    GPIO_setDirectionMode(28, GPIO_DIR_MODE_IN);
    GPIO_setDirectionMode(29, GPIO_DIR_MODE_OUT);
    SCI_performSoftwareReset(SCIA_BASE);
    SCI_setConfig(SCIA_BASE, DEVICE_LSPCLK_FREQ, 115200, (SCI_CONFIG_WLEN_8 | SCI_CONFIG_STOP_ONE | SCI_CONFIG_PAR_NONE));
    SCI_enableFIFO(SCIA_BASE);
    SCI_resetRxFIFO(SCIA_BASE);
    SCI_resetTxFIFO(SCIA_BASE);
    SCI_enableModule(SCIA_BASE);
    SCI_resetChannels(SCIA_BASE);

    CPUTimer_stopTimer(CPUTIMER2_BASE);
    CPUTimer_setPeriod(CPUTIMER2_BASE, 0xFFFFFFFFUL);
    CPUTimer_setPreScaler(CPUTIMER2_BASE, 0);
    CPUTimer_reloadTimerCounter(CPUTIMER2_BASE);
    CPUTimer_setEmulationMode(CPUTIMER2_BASE, CPUTIMER_EMULATIONMODE_RUNFREE);
    CPUTimer_startTimer(CPUTIMER2_BASE);
}

uint32_t fb_port_cycles(void) { return 0xFFFFFFFFUL - CPUTimer_getTimerCount(CPUTIMER2_BASE); }

uint32_t fb_port_clock_hz(void) { return DEVICE_SYSCLK_FREQ; }

void fb_port_putchar(char c)
{
    while (SCI_getTxFIFOStatus(SCIA_BASE) >= SCI_FIFO_TX15) {
    }
    SCI_writeCharNonBlocking(SCIA_BASE, (uint16_t) c);
}

int main(void)
{
    fb_port_init();
    (void) fb_main();
    for (;;) {
    }
}

/*
 * Hardware layer for littlefs on the LAUNCHXL-F2800137 (TMS320F2800137, C28x, 120 MHz).
 *   SCI-A on GPIO28 (RX) and GPIO29 (TX) at 115200 8N1: the on-board XDS110 carries it to the Mac as a serial port. Polled, no interrupts.
 *   CPU Timer 1 runs free over 32 bits: the time base.
 */
#include <string.h>
#include "driverlib.h"
#include "device.h"
#include "hw.h"

extern uint16_t RamfuncsLoadStart, RamfuncsLoadSize, RamfuncsRunStart;

void hw_putc(int c)
{
    while (SCI_getTxFIFOStatus(SCIA_BASE) == SCI_FIFO_TX16) {}
    SCI_writeCharNonBlocking(SCIA_BASE, (uint16_t)c);
}
unsigned long hw_cycles(void) { return 0xFFFFFFFFUL - CPUTimer_getTimerCount(CPUTIMER1_BASE); }
void hw_led(int on) { GPIO_writePin(20, on ? 1 : 0); }

void hw_init(void)
{
    /* flash build: .TI.ramfunc (Flash_initModule and friends) must be in RAM before Device_init calls it */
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
    CPUTimer_stopTimer(CPUTIMER1_BASE);
    CPUTimer_setPeriod(CPUTIMER1_BASE, 0xFFFFFFFFUL);
    CPUTimer_setPreScaler(CPUTIMER1_BASE, 0);
    CPUTimer_reloadTimerCounter(CPUTIMER1_BASE);
    CPUTimer_setEmulationMode(CPUTIMER1_BASE, CPUTIMER_EMULATIONMODE_RUNFREE);
    CPUTimer_startTimer(CPUTIMER1_BASE);
}

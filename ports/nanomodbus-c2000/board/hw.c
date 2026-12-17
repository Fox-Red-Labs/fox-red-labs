/*
 * Hardware layer for nanoMODBUS on the LAUNCHXL-F2800137 (TMS320F2800137, C28x, 120 MHz).
 *   SCI-A on GPIO28 (RX) and GPIO29 (TX) at 115200 8N1: the on-board XDS110 carries it to the Mac as a serial port. Polled, no interrupts.
 *   CPU Timer 1 runs free over 32 bits: the time base.
 *   SCI-B: internal loopback (SCICCR LOOPBKENA). No pin is muxed to SCI-B, so nothing leaves the chip; the transmitter feeds the receiver.
 */
#include <string.h>
#include "driverlib.h"
#include "device.h"
#include "hw.h"

extern uint16_t RamfuncsLoadStart, RamfuncsLoadSize, RamfuncsRunStart;
static unsigned long g_tx, g_rx, g_err, g_baud;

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

void hw_sci_init(unsigned long baud)
{
    uint32_t brr;
    SysCtl_enablePeripheral(SYSCTL_PERIPH_CLK_SCIB);
    SCI_performSoftwareReset(SCIB_BASE);
    SCI_setConfig(SCIB_BASE, DEVICE_LSPCLK_FREQ, baud, (SCI_CONFIG_WLEN_8 | SCI_CONFIG_STOP_ONE | SCI_CONFIG_PAR_NONE));
    SCI_enableFIFO(SCIB_BASE);
    SCI_resetRxFIFO(SCIB_BASE);
    SCI_resetTxFIFO(SCIB_BASE);
    SCI_enableLoopback(SCIB_BASE);
    SCI_enableModule(SCIB_BASE);
    SCI_resetChannels(SCIB_BASE);
    brr = (uint32_t)(DEVICE_LSPCLK_FREQ / (baud * 8UL)) - 1UL;   /* the divisor SCI_setConfig programs */
    g_baud = (unsigned long)(DEVICE_LSPCLK_FREQ / (8UL * (brr + 1UL)));
    g_tx = g_rx = g_err = 0;
}

unsigned hw_sci_xfer(const unsigned int *tx, unsigned n, unsigned int *rx)
{
    unsigned sent = 0, got = 0;
    uint32_t t0 = (uint32_t)hw_cycles();
    while (got < n) {
        uint16_t st;
        if (sent < n && SCI_getTxFIFOStatus(SCIB_BASE) < SCI_FIFO_TX16) {
            SCI_writeCharNonBlocking(SCIB_BASE, (uint16_t)(tx[sent] & 0xFFU));
            sent++;
        }
        st = SCI_getRxStatus(SCIB_BASE);
        if (st & SCI_RXSTATUS_ERROR) {
            g_err++;
            SCI_performSoftwareReset(SCIB_BASE);   /* clears the error flags and the FIFOs; the byte is lost, the caller sees a short count */
            SCI_enableModule(SCIB_BASE);
            SCI_resetChannels(SCIB_BASE);
        }
        while (SCI_getRxFIFOStatus(SCIB_BASE) != SCI_FIFO_RX0 && got < n) {
            rx[got++] = SCI_readCharNonBlocking(SCIB_BASE) & 0xFFU;
        }
        if ((uint32_t)hw_cycles() - t0 > 120000000UL) break;   /* 1 s: give up, the caller sees a short count */
    }
    g_tx += sent; g_rx += got;
    return got;
}
unsigned long hw_sci_tx_total(void) { return g_tx; }
unsigned long hw_sci_rx_total(void) { return g_rx; }
unsigned long hw_sci_rx_errors(void) { return g_err; }
unsigned long hw_sci_baud_actual(void) { return g_baud; }

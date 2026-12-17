/* Hardware layer for Unity on the LAUNCHXL-F2800137: clock, SCI-A console, nothing else.
 * Adapted from ports/canopennode-c2000/board/hw.c (clock and SCI-A set-up). */
#include <string.h>
#include "driverlib.h"
#include "device.h"
#include "board.h"

extern uint16_t RamfuncsLoadStart, RamfuncsLoadSize, RamfuncsRunStart;

void board_putc(int c)
{
    while (SCI_getTxFIFOStatus(SCIA_BASE) == SCI_FIFO_TX16) {}
    SCI_writeCharNonBlocking(SCIA_BASE, (uint16_t)c);
}

void board_flush(void)
{
    while (SCI_getTxFIFOStatus(SCIA_BASE) != SCI_FIFO_TX0) {}
    DEVICE_DELAY_US(200);   /* one more character time (87 us at 115200 baud) for the shift register */
}

void board_init(void)
{
    /* flash build: .TI.ramfunc (Flash_initModule and friends) must be in RAM before Device_init calls it */
    memcpy(&RamfuncsRunStart, &RamfuncsLoadStart, (size_t)&RamfuncsLoadSize);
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
}

void board_end(int failures)
{
    const char *s = "#FRL END\r\n";
    while (*s) board_putc(*s++);
    board_flush();
    (void)failures;
    for (;;) {}
}

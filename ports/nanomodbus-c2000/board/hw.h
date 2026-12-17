/* Hardware layer for nanoMODBUS on the F2800137: clock, SCI-A console, CPU timer 1 clock, SCI-B in internal loopback.
 * Only plain unsigned types cross this header: hw.c includes driverlib, whose uint8_t differs from the port's. */
#ifndef HW_H
#define HW_H
void hw_init(void);                       /* clock 120 MHz, GPIO, SCI-A 115200 on GPIO28/29, timer */
void hw_putc(int c);
unsigned long hw_cycles(void);            /* 120 MHz free-running, wraps every 35.8 s */
void hw_led(int on);
/* SCI-B in loopback (LOOPBKENA): no pin muxed. One octet per 16-bit word. */
void hw_sci_init(unsigned long baud);
/* Sends n octets through the SCI-B transmitter, collects what its receiver gets (draining while sending), returns the count received. */
unsigned hw_sci_xfer(const unsigned int *tx, unsigned n, unsigned int *rx);
unsigned long hw_sci_tx_total(void);
unsigned long hw_sci_rx_total(void);
unsigned long hw_sci_rx_errors(void);     /* overrun, framing, parity and break flags seen */
unsigned long hw_sci_baud_actual(void);
#endif

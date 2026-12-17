/* Hardware layer for the F2800137: clock, SCI-A console, CPU timer 1 clock, DCAN in internal loopback.
 * Only plain unsigned types cross this header: hw.c includes driverlib, whose uint8_t differs from the stack's. */
#ifndef HW_H
#define HW_H
void hw_init(void);                       /* clock 120 MHz, GPIO, SCI-A 115200 on GPIO28/29, timer */
void hw_putc(int c);
unsigned long hw_cycles(void);            /* 120 MHz free-running, wraps every 35.8 s */
void hw_led(int on);
/* DCAN. One octet per 16-bit word in data. Standard (11 bit) frames only. */
int  hw_can_init(unsigned long kbps);     /* 0 on success; internal loopback, silent, no pin muxed */
void hw_can_stop(void);
int  hw_can_tx_free(void);                /* 1 when the transmit mailbox can take a frame */
void hw_can_send(unsigned long id, unsigned int dlc, const unsigned int *data, int rtr);
int  hw_can_recv(unsigned long *id, unsigned int *dlc, unsigned int *data, int *rtr, int *ext); /* 1 when a frame was read */
unsigned int hw_can_status(void);         /* DCAN error and status register */
void hw_can_errcnt(unsigned int *tec, unsigned int *rec);
unsigned long hw_can_lost(void);          /* receive overruns seen */
#endif

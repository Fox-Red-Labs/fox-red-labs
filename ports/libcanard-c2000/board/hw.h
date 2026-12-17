/* Hardware layer for the libcanard checks on the F2800137: clock, SCI-A console, CPU timer 1, DCAN classic CAN in internal loopback. */
#ifndef HW_H
#define HW_H
void hw_init(void);                       /* clock 120 MHz, GPIO, SCI-A 115200 on GPIO28/29, timer */
void hw_putc(int c);
unsigned long hw_cycles(void);            /* 120 MHz free-running, wraps every 35.8 s */
void hw_led(int on);
/* DCAN. One octet per 16-bit word in data. Extended (29-bit) identifiers only. */
int  hw_can_init(unsigned long bps);      /* 0 on success; internal loopback with silent mode, no pin muxed */
int  hw_can_tx_free(void);                /* 1 when the transmit mailbox can take a frame */
void hw_can_send(unsigned long id, unsigned dlc, const unsigned char *data);
int  hw_can_pending(void);                /* 1 when a receive mailbox holds a frame */
int  hw_can_recv(unsigned long *id, unsigned *dlc, unsigned char *data); /* 1 when a frame was read */
unsigned long hw_can_status(void);        /* DCAN error and status register */
#endif

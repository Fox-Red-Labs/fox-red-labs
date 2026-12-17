/* Hardware layer for the nanopb checks on the F2800137: clock, SCI-A console, CPU timer 1 as a cycle counter. */
#ifndef HW_H
#define HW_H
void hw_init(void);                       /* clock 120 MHz, GPIO, SCI-A 115200 on GPIO28/29, timer */
void hw_putc(int c);
unsigned long hw_cycles(void);            /* 120 MHz free-running, wraps every 35.8 s */
void hw_led(int on);
#endif

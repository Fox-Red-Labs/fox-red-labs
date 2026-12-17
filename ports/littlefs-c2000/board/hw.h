/* Hardware layer for littlefs on the F2800137: clock, SCI-A console, CPU timer 1 as a free-running counter.
 * Only plain unsigned types cross this header: hw.c includes driverlib, whose uint8_t differs from littlefs's. */
#ifndef HW_H
#define HW_H
void hw_init(void);                       /* clock 120 MHz, GPIO, SCI-A 115200 on GPIO28/29, timer */
void hw_putc(int c);
unsigned long hw_cycles(void);            /* 120 MHz free-running, wraps every 35.8 s */
#endif

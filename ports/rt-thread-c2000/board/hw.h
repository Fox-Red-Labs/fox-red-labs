/* Hardware layer for RT-Thread on the LAUNCHXL-F2800137. This header uses no RT-Thread or driverlib types, because RT-Thread's
 * rtconfig_project.h and C2000Ware's hw_types.h each typedef uint8_t, and one file cannot include both. */
#ifndef FRL_HW_H
#define FRL_HW_H
extern void (*hw_rx_notify)(void);   /* called from the SCI receive interrupt after bytes were queued */
void hw_init(void);                  /* copy ramfuncs to RAM, Device_init, GPIO, SCI-A, CPU timers 1 and 2, interrupt vectors */
void hw_putc(int c);                 /* polled transmit */
int  hw_getc(void);                  /* next received byte or -1 */
unsigned long hw_cycles(void);       /* CPU timer 1 down-counter, one count per SYSCLK cycle; wraps after 2^32 */
unsigned long hw_sysclk(void);
void hw_led(int on);                 /* LED1, GPIO20 */
unsigned int hw_rx_overruns(void);
#ifdef FRL_ST0TEST
void hw_timer0_start(unsigned long hz, void (*isr)(void));   /* ST0 test only: CPU timer 0 interrupt (PIE 1.7) at hz */
#endif
#endif

/* Board layer for the armink libraries on the LP-MSPM0G3519: console, clock, reset. Same calls as the LP-EM-CC2340R5 layer. */
#ifndef HAL_H
#define HAL_H
#include <stdint.h>
#include <stddef.h>
void hal_init(void);
void hal_write(const char *s, size_t n);      /* polled UART FIFO, adds CR before LF; safe inside a fault handler */
int hal_read(char *c, int n);                 /* non-blocking, from the receive ring buffer filled by the UART interrupt */
void hal_printf(const char *fmt, ...);
uint32_t hal_us(void);                        /* microseconds since start-up, from SysTick */
void hal_reset(void);                         /* chip reset by software */
#endif

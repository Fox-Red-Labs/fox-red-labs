#ifndef HAL_H
#define HAL_H
#include <stdint.h>
void hal_init(void);
uint32_t hal_cpu_hz(void);
uint32_t hal_us(void);          // microseconds since boot, 1 ms SysTick plus the down-counter
void hal_delay_ms(uint32_t ms);
void hal_putc(int c);
void hal_led(int on);
#endif

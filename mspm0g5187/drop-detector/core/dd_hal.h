#ifndef DD_HAL_H
#define DD_HAL_H
#include <stdint.h>
#include "dd_store.h"
void dd_hal_init(void);
uint32_t dd_hal_ms(void);
void dd_hal_uart_write(const char *s, uint32_t n);
int dd_hal_uart_read(void);          /* -1 if none */
void dd_hal_led(int on);
extern const dd_flash_t dd_hal_flash;
uint32_t dd_hal_reset_cause(void);
int dd_hal_reset_is_power_loss(void);   /* 1 = brown-out, power-up or unknown cause */
void dd_hal_reset_boot(void);
void dd_hal_arm_cut(int k);          /* bench: the k-th flash word program from now resets the part instead of writing (a power cut before that word) */
#endif

/* The four drivers of the native-path application. Each is one file in st/ (written on ST's HAL) and one in dl/ (the same behaviour on TI DriverLib).
   main.c and this header are the same in every step. */
#ifndef NP_DRV_H
#define NP_DRV_H
#include <stdint.h>

/* platform: start-up, clock, millisecond tick (plat/plat_hal.c on the layer, plat/plat_native.c without it) */
void plat_init(void);
uint32_t plat_ms(void);
void plat_delay_ms(uint32_t ms);

/* GPIO: PA0, the LaunchPad kit's LED1, as an output whose level is read back */
void gpio_init(void);
void gpio_write(int level);
void gpio_toggle(void);
int gpio_read(void);

/* timer: a 1 kHz periodic interrupt that counts */
void timer_init(void);
void timer_start(void);
void timer_stop(void);
uint32_t timer_ticks(void);

/* SPI: one 8-bit transfer, controller, internal loopback (build flag FR_SPI_INTERNAL_LOOPBACK) so no wire is needed */
void spi_init(void);
int spi_exchange(const uint8_t *tx, uint8_t *rx, uint16_t n);     /* 0 when the transfer completed */

/* logger: text to the LaunchPad kit's console UART, 115200 8N1 */
void log_init(void);
int log_write(const char *s, uint16_t n);                         /* 0 when every byte was accepted */
uint32_t log_total(void);                                         /* bytes accepted so far */
#endif

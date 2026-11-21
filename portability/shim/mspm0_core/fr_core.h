/* Shared MSPM0G3507 core for the NXP MCUXpresso and Renesas FSP shims: tick, delay, pin lookup, and the UART0, SPI1 and I2C1
 * set-up that both vendor layers call. No vendor names here. Pins (LP-MSPM0G3507): UART0 PA10 TX and PA11 RX (the XDS110 backchannel),
 * SPI1 PB9 SCLK, PB8 PICO, PB7 POCI, I2C1 PB2 SCL and PB3 SDA, LED1 PA0. Change the pin lines in fr_core.c for another board. */
#ifndef FR_CORE_H
#define FR_CORE_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <ti/devices/msp/msp.h>
#include <ti/driverlib/driverlib.h>
#include <ti/driverlib/m0p/dl_core.h>
#ifdef __cplusplus
extern "C" {
#endif
#ifndef FR_CPUCLK_HZ
#define FR_CPUCLK_HZ 32000000u
#endif
void fr_core_init(void);                         /* SysConfig clock set-up, GPIO power, 1 ms SysTick; safe to call twice */
uint32_t fr_ms(void);
void fr_delay_ms(uint32_t ms);
void fr_delay_us(uint32_t us);
int  fr_pincm(GPIO_Regs *port, int pin);         /* 0-based IOMUX index, or -1 when the pin is not on the LQFP-64 */
void fr_gpio_out(GPIO_Regs *port, int pin, int level);
void fr_gpio_in(GPIO_Regs *port, int pin, int pull);          /* pull: 0 none, 1 up, 2 down */
void fr_gpio_edge(GPIO_Regs *port, int pin, int edge);        /* edge: 1 rising, 2 falling, 3 both; arms the pin interrupt */
typedef struct { uint32_t baud; uint8_t parity; /* 0 none 1 even 2 odd */ uint8_t two_stop; uint8_t bits7; uint8_t loopback; } fr_uart_cfg_t;
void fr_uart0_init(const fr_uart_cfg_t *c);      /* routes PA10 and PA11; FIFOs on; RX interrupt left to the vendor layer */
void fr_uart0_put(uint8_t b);                    /* blocking */
int  fr_uart0_get(uint8_t *b);                   /* non-blocking: 1 when a byte was read */
void fr_uart0_flush(void);
typedef struct { uint32_t baud; uint8_t cpol, cpha, lsb, bits, loopback; } fr_spi_cfg_t;
void fr_spi1_init(const fr_spi_cfg_t *c);        /* controller mode; chip select stays a GPIO the application drives */
uint32_t fr_spi1_xfer(uint32_t tx);              /* one frame out and in */
void fr_i2c1_init(uint32_t hz);                  /* controller, internal pull-ups, clock stretching on */
#ifdef __cplusplus
}
#endif
#endif

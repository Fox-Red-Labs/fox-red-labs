#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <ti/devices/DeviceFamily.h>
#include DeviceFamily_constructPath(driverlib/uart.h)
#include DeviceFamily_constructPath(inc/hw_memmap.h)
#include DeviceFamily_constructPath(cmsis/device.h)
#include <ti/drivers/Board.h>
#include <ti/drivers/UART2.h>
#include <ti/drivers/dpl/ClockP.h>
#include <ti/drivers/dpl/HwiP.h>
#include "ti_drivers_config.h"
#include "hal.h"

static UART2_Handle uart;
static uint32_t tick_us;

void hal_init(void)
{
    UART2_Params p;
    UART2_Params_init(&p);
    p.baudRate = 115200;
    p.readMode = UART2_Mode_NONBLOCKING;
    p.writeMode = UART2_Mode_NONBLOCKING;
    uart = UART2_open(CONFIG_UART2_0, &p);
    UART2_rxEnable(uart);
    UARTEnableTx(UART0_BASE);                    /* the driver only enables TX while its own write is running; this file writes the FIFO itself */
    tick_us = ClockP_getSystemTickPeriod();
}

static void putc_poll(uint8_t c)
{
    uint32_t spin = 2000000;                      /* about 0.1 s at 48 MHz: never hang the fault handler on a stuck UART */
    while (!UARTSpaceAvailable(UART0_BASE) && --spin) {}
    UARTPutCharNonBlocking(UART0_BASE, c);
}

void hal_write(const char *s, size_t n)
{
    while (n--) {
        char c = *s++;
        if (c == '\n') putc_poll('\r');
        putc_poll((uint8_t)c);
    }
}

int hal_read(char *c, int n)
{
    size_t got = 0;
    if (!uart) return 0;
    UART2_read(uart, c, n, &got);
    return (int)got;
}

void hal_printf(const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof buf - 1) n = sizeof buf - 1;
    if (n > 0) hal_write(buf, (size_t)n);
}

uint32_t hal_us(void)
{
    return ClockP_getSystemTicks() * (tick_us ? tick_us : ClockP_getSystemTickPeriod());
}

void hal_reset(void)
{
    while (UARTBusy(UART0_BASE)) {}
    NVIC_SystemReset();
}

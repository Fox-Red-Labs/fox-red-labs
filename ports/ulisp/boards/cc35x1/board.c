/*
 * Board layer for uLisp on the LP-EM-CC35X1 (CC3551E, Cortex-M33 160 MHz, code in external flash), Wi-Fi SDK 10.20.00.39, FreeRTOS.
 * Implements ports/ulisp/shim/frl_hal.h: the back-channel UART2 at 115200 (receive ring in the driver), milliseconds from the
 * FreeRTOS tick (1 kHz), microseconds from the tick plus SysTick's down-counter (SysTick counts CPU cycles), one LED (Arduino pin 13).
 * Built as the SDK drivers/uart2echo example's uart2echo.c, so TI's main_freertos.c starts mainThread() (mainthread.cpp) in a pthread.
 */
#include <stdint.h>
#include <stddef.h>
#include <ti/drivers/UART2.h>
#include <ti/drivers/GPIO.h>
#include <ti/drivers/dpl/ClockP.h>
#include <ti/devices/DeviceFamily.h>
#include DeviceFamily_constructPath(cmsis/device.h)
#include <FreeRTOS.h>
#include <task.h>
#include "ti_drivers_config.h"
#include "frl_hal.h"

static UART2_Handle uart;
static uint32_t cpu_hz = 160000000;
static uint8_t led_out;
uint32_t frl_stack_floor;   /* lowest stack address uLisp may use; set by mainThread() */

uint32_t hal_cpu_hz(void) { return cpu_hz; }
uint32_t hal_ms(void) { return (uint32_t)xTaskGetTickCount(); }
uint32_t hal_us(void)
{
    TickType_t t1, t2;
    uint32_t v, load = SysTick->LOAD + 1U;
    do { t1 = xTaskGetTickCount(); v = SysTick->VAL; t2 = xTaskGetTickCount(); } while (t1 != t2);
    return (uint32_t)t1 * 1000u + (load - v) / (cpu_hz / 1000000u);
}
void hal_delay_ms(uint32_t ms) { vTaskDelay(ms / portTICK_PERIOD_MS + 1); }

void hal_putc(int c)
{
    uint8_t b = (uint8_t)c;
    size_t w;
    UART2_write(uart, &b, 1, &w);
}
int hal_getc(void)
{
    uint8_t b;
    size_t n = 0;
    UART2_readTimeout(uart, &b, 1, &n, 0);
    return n == 1 ? b : -1;
}

int hal_pin_count(void) { return 1; }
void hal_pin_mode(int i, int mode)
{
    if (i != 0) return;
    led_out = (mode == 1);
    if (mode == 1) GPIO_setConfig(CONFIG_GPIO_LED_0, GPIO_CFG_OUT_STD | GPIO_CFG_OUT_LOW);
    else if (mode == 2) GPIO_setConfig(CONFIG_GPIO_LED_0, GPIO_CFG_IN_PU);
    else if (mode == 3) GPIO_setConfig(CONFIG_GPIO_LED_0, GPIO_CFG_IN_PD);
    else GPIO_setConfig(CONFIG_GPIO_LED_0, GPIO_CFG_IN_NOPULL);
}
void hal_pin_write(int i, int v) { if (i == 0 && led_out) GPIO_write(CONFIG_GPIO_LED_0, v ? 1 : 0); }
int hal_pin_read(int i) { return i == 0 ? (int)GPIO_read(CONFIG_GPIO_LED_0) : 0; }

void hal_init(void)
{
    UART2_Params up;
    ClockP_FreqHz f;
    GPIO_init();
    UART2_Params_init(&up);
    up.baudRate = 115200;
    uart = UART2_open(CONFIG_UART2_0, &up);
    ClockP_getCpuFreq(&f);
    cpu_hz = f.lo;
    GPIO_setConfig(CONFIG_GPIO_LED_0, GPIO_CFG_IN_NOPULL);
#ifdef FRL_LED_OUT
    hal_pin_mode(0, 1);
#endif
}

int strcasecmp(const char *a, const char *b)
{
    for (;; a++, b++) {
        int x = *(const unsigned char *)a, y = *(const unsigned char *)b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y || x == 0) return x - y;
    }
}

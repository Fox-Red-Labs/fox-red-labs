/*
 * RT-Thread board layer for the LAUNCHXL-F2800137. Written for this port: the F28379D package's board.c assumes the F2837xD
 * header files, two CPUs and a serial driver built on RT-Thread's serial framework; this one is a small console device
 * over hw.c (driverlib) so the 36 kB of RAM goes to threads.
 */
#include <string.h>
#include <rtthread.h>
#include <rthw.h>
#include "hw.h"

/* The kernel heap: rt_system_heap_init() takes it from a static array in .bss (16-bit words on the C28x). */
#ifndef RTT_HEAP_WORDS
#define RTT_HEAP_WORDS 5120
#endif
static rt_uint8_t rtt_heap[RTT_HEAP_WORDS];
rt_uint32_t frl_heap_words = RTT_HEAP_WORDS;

static struct rt_device scia_dev;

static void rx_notify(void)
{
    if (scia_dev.rx_indicate) scia_dev.rx_indicate(&scia_dev, 1);
}

static rt_err_t scia_init(rt_device_t dev) { (void)dev; return RT_EOK; }
static rt_err_t scia_open(rt_device_t dev, rt_uint16_t oflag) { (void)dev; (void)oflag; return RT_EOK; }
static rt_err_t scia_close(rt_device_t dev) { (void)dev; return RT_EOK; }

static rt_ssize_t scia_read(rt_device_t dev, rt_off_t pos, void *buffer, rt_size_t size)
{
    rt_uint8_t *p = (rt_uint8_t *)buffer;
    rt_size_t n = 0;
    (void)dev; (void)pos;
    while (n < size)
    {
        int c = hw_getc();
        if (c < 0) break;
        p[n++] = (rt_uint8_t)c;
    }
    return (rt_ssize_t)n;
}

static rt_ssize_t scia_write(rt_device_t dev, rt_off_t pos, const void *buffer, rt_size_t size)
{
    const rt_uint8_t *p = (const rt_uint8_t *)buffer;
    rt_size_t i;
    (void)dev; (void)pos;
    for (i = 0; i < size; i++)
    {
        if (p[i] == '\n') hw_putc('\r');
        hw_putc(p[i]);
    }
    return (rt_ssize_t)size;
}

static const struct rt_device_ops scia_ops = { scia_init, scia_open, scia_close, scia_read, scia_write, RT_NULL };

void rt_hw_board_init(void)
{
    hw_init();
    rt_system_heap_init((void *)rtt_heap, (void *)(rtt_heap + RTT_HEAP_WORDS));

    scia_dev.type = RT_Device_Class_Char;
    scia_dev.ops = &scia_ops;
    hw_rx_notify = rx_notify;
    rt_device_register(&scia_dev, "scia", RT_DEVICE_FLAG_RDWR | RT_DEVICE_FLAG_INT_RX);
    rt_console_set_device("scia");
}

/* The compiler's start-up code calls _args_main; this replaces the default so that RT-Thread starts before main(). */
int _args_main(void)
{
#ifdef FRL_RAMSW
    /* link file f2800137_rtt_ramsw.cmd runs the switch path from RAM: copy it before rtthread_startup's first rt_hw_interrupt_disable */
    extern unsigned int RamfuncsLoadStart, RamfuncsLoadSize, RamfuncsRunStart;
    memcpy(&RamfuncsRunStart, &RamfuncsLoadStart, (size_t)&RamfuncsLoadSize);
#endif
    extern int rtthread_startup(void);
    rtthread_startup();
    return 0;
}

/*
 * Platform glue for nanoMODBUS on the LP-MSPM0G3507.
 * Receive: UART0 interrupt moves every byte into a 512-byte ring, so bytes that arrive while the
 * server is busy are kept. Send: blocking, one byte at a time, then wait until the shifter is empty.
 * Time: SysTick, 1 ms. nanoMODBUS asks for two timeouts: how long to wait for the first byte of a
 * request (the read timeout) and how long a gap between bytes inside a frame may be (the byte timeout).
 */
#include "nmbs_platform.h"
#include "ti_msp_dl_config.h"

#define RING_SIZE 512u /* power of two */

static volatile uint8_t  g_ring[RING_SIZE];
static volatile uint16_t g_head, g_tail;
static volatile uint32_t g_ms;
static volatile uint32_t g_overruns;

void SysTick_Handler(void)
{
    g_ms++;
}

void UART_0_INST_IRQHandler(void)
{
    if (DL_UART_Main_getPendingInterrupt(UART_0_INST) == DL_UART_MAIN_IIDX_RX) {
        while (!DL_UART_Main_isRXFIFOEmpty(UART_0_INST)) {
            uint8_t b = DL_UART_Main_receiveData(UART_0_INST);
            uint16_t next = (uint16_t) ((g_head + 1u) & (RING_SIZE - 1u));
            if (next == g_tail) {
                g_overruns++;
            } else {
                g_ring[g_head] = b;
                g_head = next;
            }
        }
    }
}

uint32_t platform_ms(void) { return g_ms; }
uint32_t platform_rx_overruns(void) { return g_overruns; }

/* Returns the bytes read, which is less than count after a timeout. timeout < 0 waits forever,
 * 0 takes what is in the ring and returns. The timeout restarts with every byte that arrives. */
static int32_t uart_read(uint8_t *buf, uint16_t count, int32_t timeout_ms, void *arg)
{
    (void) arg;
    uint16_t n = 0;
    uint32_t t0 = g_ms;
    for (;;) {
        while (n < count && g_tail != g_head) {
            buf[n++] = g_ring[g_tail];
            g_tail = (uint16_t) ((g_tail + 1u) & (RING_SIZE - 1u));
            t0 = g_ms;
        }
        if (n == count || timeout_ms == 0) return n;
        if (timeout_ms > 0 && (int32_t) (g_ms - t0) >= timeout_ms) return n;
    }
}

static int32_t uart_write(const uint8_t *buf, uint16_t count, int32_t timeout_ms, void *arg)
{
    (void) timeout_ms;
    (void) arg;
    for (uint16_t i = 0; i < count; i++) DL_UART_Main_transmitDataBlocking(UART_0_INST, buf[i]);
    while (DL_UART_Main_isBusy(UART_0_INST)) {
    }
    return count;
}

void platform_conf(nmbs_platform_conf *c)
{
    nmbs_platform_conf_create(c);
    c->transport = NMBS_TRANSPORT_RTU;
    c->read = uart_read;
    c->write = uart_write;
}

void platform_init(void)
{
    SysTick_Config(CPUCLK_FREQ / 1000u);
    NVIC_ClearPendingIRQ(UART_0_INST_INT_IRQN);
    NVIC_EnableIRQ(UART_0_INST_INT_IRQN);
}

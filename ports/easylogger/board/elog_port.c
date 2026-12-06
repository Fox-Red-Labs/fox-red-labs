/* EasyLogger port for the LP-MSPM0L1306 (Cortex-M0+, 4 kB RAM). Nothing in EasyLogger's own source is changed; this file is the one the library asks the user to write.
 *  output  one byte at a time to UART0 (PA8 TX), blocking: the back-channel serial port of the on-board debug probe, 921,600 baud
 *  lock    masks all interrupts (PRIMASK), nests, and remembers the longest masked time in CPU cycles (SysTick, 24 bit)
 *  time    the 1 ms tick count of TIMG0 as eight digits
 *  process and thread names: none (an empty string; the format fields stay off)
 */
#include <stdint.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "elog.h"
#include "../app/plat.h"

extern volatile uint32_t g_ms;                /* incremented by the TIMG0 interrupt, defined next to it in main.c */
static uint32_t lock_depth, lock_saved_primask, lock_t0, lock_max;
static uint32_t bytes_out;

static inline uint32_t cyc_now(void) { return (0xFFFFFFu - SysTick->VAL) & 0xFFFFFFu; }

ElogErrCode elog_port_init(void) { return ELOG_NO_ERR; }   /* UART, timer and SysTick are set up by SYSCFG_DL_init() and main() */
void elog_port_deinit(void) {}

void elog_port_output(const char *log, size_t size)
{
    bytes_out += size;
    while (size--) DL_UART_Main_transmitDataBlocking(UART_0_INST, (uint8_t)*log++);
}

void elog_port_output_lock(void)
{
    uint32_t pm = __get_PRIMASK();
    __disable_irq();
    if (lock_depth++ == 0) { lock_saved_primask = pm; lock_t0 = cyc_now(); }
}

void elog_port_output_unlock(void)
{
    if (--lock_depth == 0) {
        uint32_t d = (cyc_now() - lock_t0) & 0xFFFFFFu;
        if (d > lock_max) lock_max = d;
        if (!lock_saved_primask) __enable_irq();
    }
}

const char *elog_port_get_time(void)
{
    static char t[9];
    uint32_t v = g_ms;
    for (int i = 7; i >= 0; i--) { t[i] = (char)('0' + v % 10); v /= 10; }
    return t;
}

const char *elog_port_get_p_info(void) { return ""; }
const char *elog_port_get_t_info(void) { return ""; }

/* async mode without a thread: the library asks the application to provide this; main loop code drains the ring, so nothing to signal */
void elog_async_output_notice(void) {}

uint32_t plat_lock_max(void) { return lock_max; }
void plat_lock_max_reset(void) { lock_max = 0; }
uint32_t plat_bytes_out(void) { return bytes_out; }
void plat_reply(const char *s, size_t n)
{
    elog_port_output_lock();
    elog_port_output(s, n);
    elog_port_output_unlock();
}

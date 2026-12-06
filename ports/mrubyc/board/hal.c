/* mruby/c hardware layer, C part: console write, flush, abort. */
#include <stdint.h>
#include <string.h>
#include "hal.h"
#include "board.h"
#include "ti_msp_dl_config.h"

int mrbc_hal_write(int fd, const void *buf, int nbytes)
{
    const uint8_t *p = (const uint8_t *) buf;
    (void) fd;
    for (int i = 0; i < nbytes; i++) board_putc(p[i]);
    return nbytes;
}

int mrbc_hal_flush(int fd) { (void) fd; return 0; }

/* A fatal error (out of memory, a broken VM) prints "\x01" "A <message>", waits for the last byte to leave, and restarts the chip:
   the host sees the marker and then the start-up banner. */
void mrbc_hal_abort(const char *s)
{
    static const char tag[] = "\r\n\x01" "A ";
    for (unsigned i = 0; i < sizeof tag - 1; i++) board_putc((uint8_t) tag[i]);
    if (s) for (; *s; s++) board_putc((uint8_t) *s);
    board_putc('\n');
    while (!DL_UART_Main_isTXFIFOEmpty(UART_0_INST) || DL_UART_Main_isBusy(UART_0_INST)) { }
    NVIC_SystemReset();
    for (;;) { }
}

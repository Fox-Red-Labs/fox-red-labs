// Compile-time check that the MSPM0G5187's USB register block (TI header hw_usb.h, USB_REGISTERS_Regs, at USBFS0 + 0x2000)
// has the same offsets as the Mentor MUSB register map TinyUSB's driver is written against (musb_regs_t).
// Built by `build.sh check`; it is compiled, never linked or run: a wrong offset is a compile error.
#include <stddef.h>
#include <stdint.h>
#include "tusb.h"
#include "ti_msp_dl_config.h"
#include "portable/mentor/musb/musb_type.h"

#define SAME(ti, musb) _Static_assert(offsetof(USB_REGISTERS_Regs, ti) == offsetof(musb_regs_t, musb), #ti " vs " #musb)
SAME(FADDR, faddr);       SAME(POWER, power);        SAME(TXIS, intr_tx);       SAME(RXIS, intr_rx);
SAME(TXIE, intr_txen);    SAME(RXIE, intr_rxen);     SAME(USBIS, intr_usb);     SAME(USBIE, intr_usben);
SAME(FRAME, frame);       SAME(EPINDEX, index);      SAME(TESTMODE, testmode);  SAME(FIFO, fifo);
SAME(DEVCTL, devctl);     SAME(MISC, misc);          SAME(IDXTXFIFOSZ, txfifo_sz); SAME(IDXRXFIFOSZ, rxfifo_sz);
SAME(IDXTXFIFOADD, txfifo_addr); SAME(IDXRXFIFOADD, rxfifo_addr); SAME(EPINFO, epinfo); SAME(RAMINFO, raminfo);

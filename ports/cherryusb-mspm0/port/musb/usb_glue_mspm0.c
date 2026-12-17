/*
 * Glue for the USB full-speed block (USBFS0, a Mentor MUSB core) of TI MSPM0G518x
 * (checked on the LP-MSPM0G5187), for the CherryUSB musb device driver (usb_dc_musb.c).
 *
 * The MUSB register block sits 0x2000 bytes into the USBFS0 peripheral, so the base
 * address passed to usbd_initialize() is USBFS0_BASE + USB_REGISTERS_OFS. Its layout
 * (FADDR, POWER, TXIS ... at 0x00, FIFO window at 0x20, DEVCTL at 0x60, per-endpoint
 * registers at 0x100 + 0x10 * n, FIFO RAM size in RAMINFO) is the one in usb_musb_reg.h.
 * In front of it TI puts an interrupt wrapper (CPU_INT) and a power/mode block (GPRCM).
 *
 * Needs from the application, before usbd_initialize():
 *   - CPU clock 80 MHz and the USB clock from the USB FLL locked to the start-of-frame
 *     packet (SysConfig: USBFLLGATE referenceSource SOF, SYSCTL USB clock source USBFLL),
 *     i.e. SYSCFG_DL_init() has run.
 *   - USBFS0_IRQHandler below is the vector; nothing else routes the interrupt.
 *
 * Device mode only (the host driver usb_hc_musb.c is not wired here).
 */
#include "usbd_core.h"
#include "usb_musb_reg.h"
#include "ti_msp_dl_config.h"

#define MSPM0_USB_RAM_SIZE 2048 /* RAMINFO reads 0x09 on the LP-MSPM0G5187 (hw_usb.h: RAMBITS 9 = 2 kB of FIFO RAM) */

/* USBFS0 GPRCM keys and bits (hw_usb.h keeps them under other names) */
#define MSPM0_USB_RSTCTL_KEY   (0xB1000000U)
#define MSPM0_USB_RSTCTL_STKY  (0x00000002U)
#define MSPM0_USB_RSTCTL_RESET (0x00000001U)
#define MSPM0_USB_PWREN_KEY    (0x26000000U)
#define MSPM0_USB_PWREN_ENABLE (0x00000001U)
#define MSPM0_USB_USBMODE_DEV  (0x00000002U)
#define MSPM0_USB_USBMODE_PHY  (0x00000010U) /* on-chip PHY, routes PA26 (DM) and PA27 (DP) */
/* wrapper interrupt sources: general (INTRUSB), TX endpoints, RX endpoints */
#define MSPM0_USB_IRQ_ALL (USB_IMASK_INTRTX_SET | USB_IMASK_INTRRX_SET | USB_IMASK_INTRUSB_SET)

// clang-format off
/* Endpoint 0 is fixed at 64 bytes. Endpoints 1 to 7 get separate TX and RX FIFOs of 64 bytes,
 * so any endpoint number can carry an IN and an OUT endpoint at the same time: 64 + 14 * 64 = 960 of 2048 bytes.
 * (EPINFO reads 0x77: 7 TX and 7 RX endpoints besides endpoint 0.) */
static struct musb_fifo_cfg musb_device_table[] = {
{ .ep_num = 0, .style = FIFO_TXRX, .maxpacket = 64, },
{ .ep_num = 1, .style = FIFO_TX,   .maxpacket = 64, },
{ .ep_num = 1, .style = FIFO_RX,   .maxpacket = 64, },
{ .ep_num = 2, .style = FIFO_TX,   .maxpacket = 64, },
{ .ep_num = 2, .style = FIFO_RX,   .maxpacket = 64, },
{ .ep_num = 3, .style = FIFO_TX,   .maxpacket = 64, },
{ .ep_num = 3, .style = FIFO_RX,   .maxpacket = 64, },
{ .ep_num = 4, .style = FIFO_TX,   .maxpacket = 64, },
{ .ep_num = 4, .style = FIFO_RX,   .maxpacket = 64, },
{ .ep_num = 5, .style = FIFO_TX,   .maxpacket = 64, },
{ .ep_num = 5, .style = FIFO_RX,   .maxpacket = 64, },
{ .ep_num = 6, .style = FIFO_TX,   .maxpacket = 64, },
{ .ep_num = 6, .style = FIFO_RX,   .maxpacket = 64, },
{ .ep_num = 7, .style = FIFO_TX,   .maxpacket = 64, },
{ .ep_num = 7, .style = FIFO_RX,   .maxpacket = 64, },
};
// clang-format on

extern void USBD_IRQHandler(uint8_t busid);

/* The wrapper raises one NVIC line; the core's own flags are read and cleared in USBD_IRQHandler. */
void USBFS0_IRQHandler(void)
{
    (void)USBFS0->CPU_INT.IIDX; /* reading IIDX clears the wrapper's flag */
    USBD_IRQHandler(0);
}

uint8_t usbd_get_musb_fifo_cfg(struct musb_fifo_cfg **cfg)
{
    *cfg = musb_device_table;
    return sizeof(musb_device_table) / sizeof(musb_device_table[0]);
}

uint32_t usb_get_musb_ram_size(void)
{
    return MSPM0_USB_RAM_SIZE;
}

void usbd_musb_delay_ms(uint8_t ms)
{
    DL_Common_delayCycles((uint32_t)ms * (CPUCLK_FREQ / 1000U));
}

void usb_dc_low_level_init(uint8_t busid)
{
    (void)busid;

    USBFS0->GPRCM.RSTCTL = MSPM0_USB_RSTCTL_KEY | MSPM0_USB_RSTCTL_STKY | MSPM0_USB_RSTCTL_RESET;
    USBFS0->GPRCM.PWREN = MSPM0_USB_PWREN_KEY | MSPM0_USB_PWREN_ENABLE;
    while ((USBFS0->GPRCM.PWREN & MSPM0_USB_PWREN_ENABLE) == 0) {
    }
    while ((SYSCTL->SOCLOCK.SYSSTATUS & SYSCTL_SYSSTATUS_USBFS0READY_MASK) != SYSCTL_SYSSTATUS_USBFS0READY_TRUE) {
    }

    /* device only, on-chip PHY */
    USBFS0->USBMODE |= MSPM0_USB_USBMODE_DEV | MSPM0_USB_USBMODE_PHY;

    NVIC_ClearPendingIRQ(USBFS0_INT_IRQn);
    USBFS0->CPU_INT.ICLR = USB_ICLR_INTRUSB_CLR | USB_ICLR_VUSBPWRDN_CLR;
    USBFS0->CPU_INT.IMASK |= MSPM0_USB_IRQ_ALL;
    NVIC_EnableIRQ(USBFS0_INT_IRQn);
}

void usb_dc_low_level_deinit(uint8_t busid)
{
    (void)busid;

    NVIC_DisableIRQ(USBFS0_INT_IRQn);
    USBFS0->CPU_INT.IMASK &= ~MSPM0_USB_IRQ_ALL;
    USBFS0->GPRCM.PWREN = MSPM0_USB_PWREN_KEY;
}

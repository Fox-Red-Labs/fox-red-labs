/*
    ChibiOS port to the TI MSPM0G518x (Cortex-M0+). Written for this port.
    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

/**
 * @file    TI/MSPM0/hal_usb_lld.c
 * @brief   MSPM0G518x USB full-speed device driver code (Mentor MUSB core, CPU-driven FIFOs).
 */
#include <string.h>
#include "hal.h"

#if (HAL_USE_USB == TRUE) || defined(__DOXYGEN__)

/*===========================================================================*/
/* MUSB registers (the core sits 0x2000 bytes into the USBFS0 block).        */
/*===========================================================================*/
#define MU_BASE         ((uintptr_t)USBFS0_BASE + 0x2000U)
#define MU8(o)          (*(volatile uint8_t *)(MU_BASE + (o)))
#define MU16(o)         (*(volatile uint16_t *)(MU_BASE + (o)))
#define MU32(o)         (*(volatile uint32_t *)(MU_BASE + (o)))
#define MU_FADDR        MU8(0x000)
#define MU_POWER        MU8(0x001)
#define MU_TXIS         MU16(0x002)
#define MU_RXIS         MU16(0x004)
#define MU_TXIE         MU16(0x006)
#define MU_RXIE         MU16(0x008)
#define MU_IS           MU8(0x00A)
#define MU_IE           MU8(0x00B)
#define MU_FRAME        MU16(0x00C)
#define MU_EPIDX        MU8(0x00E)
#define MU_FIFO(n)      (*(volatile uint32_t *)(MU_BASE + 0x20U + 4U * (n)))
#define MU_FIFO8(n)     (*(volatile uint8_t *)(MU_BASE + 0x20U + 4U * (n)))
#define MU_DEVCTL       MU8(0x060)
#define MU_TXFIFOSZ     MU8(0x062)
#define MU_RXFIFOSZ     MU8(0x063)
#define MU_TXFIFOADD    MU16(0x064)
#define MU_RXFIFOADD    MU16(0x066)
/* per-endpoint registers, directly addressed (not through EPIDX) */
#define EP_TXMAXP(n)    MU16(0x100U + 0x10U * (n) + 0x0)
#define EP_CSRL0(n)     MU8(0x100U + 0x10U * (n) + 0x2)   /* also TXCSRL */
#define EP_CSRH0(n)     MU8(0x100U + 0x10U * (n) + 0x3)   /* also TXCSRH */
#define EP_RXMAXP(n)    MU16(0x100U + 0x10U * (n) + 0x4)
#define EP_RXCSRL(n)    MU8(0x100U + 0x10U * (n) + 0x6)
#define EP_RXCSRH(n)    MU8(0x100U + 0x10U * (n) + 0x7)
#define EP_COUNT(n)     MU16(0x100U + 0x10U * (n) + 0x8)  /* COUNT0 and RXCOUNT */

#define POWER_SOFTCONN  (1U << 6)
#define POWER_RESUME    (1U << 2)
#define IS_RESET        (1U << 2)
#define IS_RESUME       (1U << 1)
#define IS_SUSPEND      (1U << 0)
#define IS_SOF          (1U << 3)
#define DEVCTL_SESSION  (1U << 0)
#define DEVCTL_HOST     (1U << 2)

#define CSRL0_SETENDC   (1U << 7)
#define CSRL0_RXRDYC    (1U << 6)
#define CSRL0_STALL     (1U << 5)
#define CSRL0_SETEND    (1U << 4)
#define CSRL0_DATAEND   (1U << 3)
#define CSRL0_STALLED   (1U << 2)
#define CSRL0_TXRDY     (1U << 1)
#define CSRL0_RXRDY     (1U << 0)

#define TXCSRL_CLRDT    (1U << 6)
#define TXCSRL_STALLED  (1U << 5)
#define TXCSRL_STALL    (1U << 4)
#define TXCSRL_FLUSH    (1U << 3)
#define TXCSRL_UNDRN    (1U << 2)
#define TXCSRL_TXRDY    (1U << 0)
#define TXCSRH_ISO      (1U << 6)
#define TXCSRH_MODE     (1U << 5)
#define RXCSRL_CLRDT    (1U << 7)
#define RXCSRL_STALLED  (1U << 6)
#define RXCSRL_STALL    (1U << 5)
#define RXCSRL_FLUSH    (1U << 4)
#define RXCSRL_RXRDY    (1U << 0)
#define RXCSRH_ISO      (1U << 6)

/* TI wrapper keys and bits (hw_usb.h keeps them under other names) */
#define GPRCM_RSTCTL_KEY    0xB1000000U
#define GPRCM_RSTCTL_STKY   0x00000002U
#define GPRCM_RSTCTL_RESET  0x00000001U
#define GPRCM_PWREN_KEY     0x26000000U
#define GPRCM_PWREN_ENABLE  0x00000001U
#define USBMODE_DEV         0x00000002U
#define USBMODE_PHY         0x00000010U
#define WRAP_IRQ_ALL        (USB_IMASK_INTRTX_SET | USB_IMASK_INTRRX_SET | USB_IMASK_INTRUSB_SET)

#define EP0_MPS             64U
#define EPMPS               64U

/* FIFO RAM (2 kB): endpoint 0 at 0 (64 bytes), then for each endpoint 1 to 7 a 64-byte TX FIFO and a 64-byte RX FIFO. */
#define FIFO_SZ_64          3U          /* log2(64 / 8) */

/*===========================================================================*/
/* Driver exported variables.                                                */
/*===========================================================================*/
#if (MSPM0_USB_USE_USB0 == TRUE) || defined(__DOXYGEN__)
USBDriver USBD1;
#endif

/*===========================================================================*/
/* Driver local variables and types.                                         */
/*===========================================================================*/
typedef enum { E0_SETUP, E0_IN_DATA, E0_OUT_DATA, E0_IN_STATUS, E0_IN_ZLP, E0_STALL } e0state_t;

static union {
  USBInEndpointState in;
  USBOutEndpointState out;
} ep0_state;

static const USBEndpointConfig ep0config = {
  USB_EP_MODE_TYPE_CTRL, _usb_ep0setup, _usb_ep0in, _usb_ep0out,
  EP0_MPS, EP0_MPS, &ep0_state.in, &ep0_state.out
};

static volatile e0state_t e0state = E0_SETUP;
static volatile bool e0_status_out_pending;     /* the HAL asked for the status OUT of an IN request: nothing arrives, report it from the interrupt */
static uint16_t e0_wlength;                     /* wLength of the current setup packet */

/*===========================================================================*/
/* Driver local functions.                                                   */
/*===========================================================================*/
static void write_packet(unsigned ep, const uint8_t *buf, size_t len) {
  if (((uint32_t)buf & 3U) != 0U) {
    while (len-- > 0U) { MU_FIFO8(ep) = *buf++; }
  }
  else {
    const uint32_t *w = (const uint32_t *)(const void *)buf;
    size_t n = len >> 2;
    while (n-- > 0U) { MU_FIFO(ep) = *w++; }
    buf = (const uint8_t *)w;
    len &= 3U;
    while (len-- > 0U) { MU_FIFO8(ep) = *buf++; }
  }
}

static void read_packet(unsigned ep, uint8_t *buf, size_t len) {
  if (((uint32_t)buf & 3U) != 0U) {
    while (len-- > 0U) { *buf++ = MU_FIFO8(ep); }
  }
  else {
    uint32_t *w = (uint32_t *)(void *)buf;
    size_t n = len >> 2;
    while (n-- > 0U) { *w++ = MU_FIFO(ep); }
    buf = (uint8_t *)w;
    len &= 3U;
    while (len-- > 0U) { *buf++ = MU_FIFO8(ep); }
  }
}

static void fifo_config(void) {
  unsigned ep;
  uint16_t off = 0U;

  MU_EPIDX = 0U;
  MU_TXFIFOSZ = FIFO_SZ_64; MU_TXFIFOADD = off >> 3;
  MU_RXFIFOSZ = FIFO_SZ_64; MU_RXFIFOADD = off >> 3;
  off += 64U;
  for (ep = 1U; ep <= USB_MAX_ENDPOINTS; ep++) {
    MU_EPIDX = ep;
    MU_TXFIFOSZ = FIFO_SZ_64; MU_TXFIFOADD = off >> 3; off += 64U;
    MU_RXFIFOSZ = FIFO_SZ_64; MU_RXFIFOADD = off >> 3; off += 64U;
  }
  MU_EPIDX = 0U;
}

/* Sends the next chunk of an IN transfer on endpoint ep (the first one from usb_lld_start_in). */
static void in_chunk(USBDriver *usbp, usbep_t ep) {
  USBInEndpointState *isp = usbp->epc[ep]->in_state;
  size_t remain = isp->txsize - isp->txcnt;
  size_t n = (remain > EPMPS) ? EPMPS : remain;

  isp->txlast = n;
  if (n > 0U) {
    write_packet(ep, isp->txbuf + isp->txcnt, n);
  }
  if (ep == 0U) {
    e0state = E0_IN_DATA;
    /* DATAEND goes with the last packet of the data stage: a short one, or the one that reaches what the host asked for. */
    if ((isp->txcnt + n == isp->txsize) && ((n < EPMPS) || (isp->txsize >= e0_wlength))) {
      EP_CSRL0(0) = CSRL0_TXRDY | CSRL0_DATAEND;
    }
    else {
      EP_CSRL0(0) = CSRL0_TXRDY;
    }
  }
  else {
    EP_CSRL0(ep) = TXCSRL_TXRDY;
  }
}

static void ep0_irq(USBDriver *usbp) {
  uint8_t st = EP_CSRL0(0);

  if ((st & CSRL0_STALLED) != 0U) {
    EP_CSRL0(0) &= ~CSRL0_STALLED;
    e0state = E0_SETUP;
    return;
  }
  if ((st & CSRL0_SETEND) != 0U) {
    EP_CSRL0(0) = CSRL0_SETENDC;
  }
  switch (e0state) {
  case E0_SETUP:
    if ((st & CSRL0_RXRDY) != 0U) {
      if (EP_COUNT(0) != 8U) {
        return;
      }
      _usb_isr_invoke_setup_cb(usbp, 0);
    }
    break;
  case E0_IN_DATA: {
    USBInEndpointState *isp = usbp->epc[0]->in_state;
    isp->txcnt += isp->txlast;
    if (isp->txcnt < isp->txsize) {
      in_chunk(usbp, 0);
    }
    else {
      e0state = E0_SETUP;
      _usb_isr_invoke_in_cb(usbp, 0);
    }
    break;
  }
  case E0_OUT_DATA:
    if ((st & CSRL0_RXRDY) != 0U) {
      USBOutEndpointState *osp = usbp->epc[0]->out_state;
      size_t n = EP_COUNT(0), room = osp->rxsize - osp->rxcnt;
      if (n > room) { n = room; }
      read_packet(0, osp->rxbuf + osp->rxcnt, n);
      osp->rxcnt += n;
      if ((n < EP0_MPS) || (osp->rxcnt >= osp->rxsize)) {
        EP_CSRL0(0) = CSRL0_RXRDYC | CSRL0_DATAEND;
        e0state = E0_SETUP;
        _usb_isr_invoke_out_cb(usbp, 0);
      }
      else {
        EP_CSRL0(0) = CSRL0_RXRDYC;
      }
    }
    break;
  case E0_IN_STATUS:
  case E0_IN_ZLP:
    e0state = E0_SETUP;
    _usb_isr_invoke_in_cb(usbp, 0);
    break;
  default:
    break;
  }
}

static void rx_service(USBDriver *usbp, unsigned ep) {
  USBOutEndpointState *osp;
  size_t n, room;

  if (((usbp->receiving & (1U << ep)) == 0U) || ((EP_RXCSRL(ep) & RXCSRL_RXRDY) == 0U)) {
    return;
  }
  osp = usbp->epc[ep]->out_state;
  n = EP_COUNT(ep);
  room = osp->rxsize - osp->rxcnt;
  if (n > room) { n = room; }
  read_packet(ep, osp->rxbuf + osp->rxcnt, n);
  EP_RXCSRL(ep) &= (uint8_t)~RXCSRL_RXRDY;
  osp->rxcnt += n;
  if ((n < usbp->epc[ep]->out_maxsize) || (osp->rxcnt >= osp->rxsize)) {
    _usb_isr_invoke_out_cb(usbp, ep);
  }
}

static void usb_serve_irq(USBDriver *usbp) {
  uint32_t is, txis, rxis;
  unsigned ep;

  if ((MU_DEVCTL & DEVCTL_HOST) != 0U) {
    return;
  }
  is = MU_IS;
  txis = MU_TXIS;
  rxis = MU_RXIS;
  MU_IS = (uint8_t)is;            /* the flags are cleared by writing them back, as the CherryUSB driver does */
  MU_TXIS = (uint16_t)txis;
  MU_RXIS = (uint16_t)rxis;

  if ((is & IS_RESET) != 0U) {
    e0state = E0_SETUP;
    e0_status_out_pending = false;
    _usb_reset(usbp);
  }
  if ((is & IS_SOF) != 0U) {
    _usb_isr_invoke_sof_cb(usbp);
  }
  if ((is & IS_RESUME) != 0U) {
    _usb_wakeup(usbp);
  }
  if ((is & IS_SUSPEND) != 0U) {
    _usb_suspend(usbp);
  }

  if ((usbp->state == USB_STOP) || (usbp->epc[0] == NULL)) {
    return;
  }
  txis &= MU_TXIE;
  if ((txis & 1U) != 0U) {
    ep0_irq(usbp);
  }
  /* The HAL asked for the status OUT stage of an IN request. The core completes that stage by itself (DATAEND went out with the last packet). */
  if (e0_status_out_pending) {
    e0_status_out_pending = false;
    _usb_isr_invoke_out_cb(usbp, 0);
  }
  for (ep = 1U; ep <= USB_MAX_ENDPOINTS; ep++) {
    if ((txis & (1U << ep)) != 0U) {
      USBInEndpointState *isp;
      if (usbp->epc[ep] == NULL) { continue; }
      if ((EP_CSRL0(ep) & TXCSRL_UNDRN) != 0U) { EP_CSRL0(ep) &= (uint8_t)~TXCSRL_UNDRN; }
      isp = usbp->epc[ep]->in_state;
      if ((usbp->transmitting & (1U << ep)) == 0U) { continue; }
      isp->txcnt += isp->txlast;
      if (isp->txcnt < isp->txsize) {
        in_chunk(usbp, ep);
      }
      else {
        _usb_isr_invoke_in_cb(usbp, ep);
      }
    }
  }
  /* Receive: every armed endpoint with a packet waiting (a packet that arrived before the read was armed waits in the FIFO). */
  (void)rxis;
  for (ep = 1U; ep <= USB_MAX_ENDPOINTS; ep++) {
    if ((usbp->epc[ep] != NULL) && ((usbp->receiving & (1U << ep)) != 0U)) {
      rx_service(usbp, ep);
    }
  }
}

/*===========================================================================*/
/* Driver interrupt handlers.                                                */
/*===========================================================================*/
OSAL_IRQ_HANDLER(USBFS0_IRQHandler) {
  OSAL_IRQ_PROLOGUE();
  (void)USBFS0->CPU_INT.IIDX;          /* reading IIDX clears the wrapper's flag */
#if MSPM0_USB_USE_USB0 == TRUE
  usb_serve_irq(&USBD1);
#endif
  OSAL_IRQ_EPILOGUE();
}

/*===========================================================================*/
/* Driver exported functions.                                                */
/*===========================================================================*/
void usb_lld_init(void) {
#if MSPM0_USB_USE_USB0 == TRUE
  usbObjectInit(&USBD1);
#endif
}

void usb_lld_start(USBDriver *usbp) {
  if (usbp->state == USB_STOP) {
    USBFS0->GPRCM.RSTCTL = GPRCM_RSTCTL_KEY | GPRCM_RSTCTL_STKY | GPRCM_RSTCTL_RESET;
    USBFS0->GPRCM.PWREN = GPRCM_PWREN_KEY | GPRCM_PWREN_ENABLE;
    while ((USBFS0->GPRCM.PWREN & GPRCM_PWREN_ENABLE) == 0U) {
    }
    while ((SYSCTL->SOCLOCK.SYSSTATUS & SYSCTL_SYSSTATUS_USBFS0READY_MASK) != SYSCTL_SYSSTATUS_USBFS0READY_TRUE) {
    }
    USBFS0->USBMODE |= USBMODE_DEV | USBMODE_PHY;      /* device only, on-chip PHY (PA26 DM, PA27 DP) */

    MU_POWER &= (uint8_t)~(1U << 5);                   /* full speed only */
    MU_EPIDX = 0U;
    MU_FADDR = 0U;
    MU_DEVCTL |= DEVCTL_SESSION;
    fifo_config();
    MU_IE = IS_RESET | IS_SUSPEND | IS_RESUME | ((usbp->config->sof_cb != NULL) ? IS_SOF : 0U);
    MU_TXIE = 1U;
    MU_RXIE = 0U;

    NVIC_ClearPendingIRQ(USBFS0_INT_IRQn);
    USBFS0->CPU_INT.ICLR = USB_ICLR_INTRUSB_CLR | USB_ICLR_VUSBPWRDN_CLR;
    USBFS0->CPU_INT.IMASK |= WRAP_IRQ_ALL;
    nvicEnableVector(USBFS0_INT_IRQn, MSPM0_USB_IRQ_PRIORITY);
  }
}

void usb_lld_stop(USBDriver *usbp) {
  if (usbp->state == USB_READY) {
    nvicDisableVector(USBFS0_INT_IRQn);
    USBFS0->CPU_INT.IMASK &= ~WRAP_IRQ_ALL;
    MU_IE = 0U; MU_TXIE = 0U; MU_RXIE = 0U;
    MU_POWER &= (uint8_t)~POWER_SOFTCONN;
    USBFS0->GPRCM.PWREN = GPRCM_PWREN_KEY;
  }
}

void usb_lld_reset(USBDriver *usbp) {
  usbp->epc[0] = &ep0config;
  MU_FADDR = 0U;
  MU_TXIE = 1U;
  MU_RXIE = 0U;
  e0state = E0_SETUP;
  usb_lld_init_endpoint(usbp, 0);
}

void usb_lld_set_address(USBDriver *usbp) {
  MU_FADDR = usbp->address;
}

void usb_lld_init_endpoint(USBDriver *usbp, usbep_t ep) {
  const USBEndpointConfig *epc = usbp->epc[ep];
  uint8_t type = (uint8_t)(epc->ep_mode & USB_EP_MODE_TYPE);

  if (ep == 0U) {
    return;
  }
  if (epc->out_maxsize != 0U) {
    EP_RXMAXP(ep) = epc->out_maxsize;
    EP_RXCSRH(ep) = (type == USB_EP_MODE_TYPE_ISOC) ? RXCSRH_ISO : 0U;
    EP_RXCSRL(ep) = ((EP_RXCSRL(ep) & RXCSRL_RXRDY) != 0U) ? (RXCSRL_CLRDT | RXCSRL_FLUSH) : RXCSRL_CLRDT;
    EP_CSRH0(ep) &= (uint8_t)~TXCSRH_MODE;
    MU_RXIE |= (uint16_t)(1U << ep);
  }
  if (epc->in_maxsize != 0U) {
    EP_TXMAXP(ep) = epc->in_maxsize;
    EP_CSRH0(ep) = ((type == USB_EP_MODE_TYPE_ISOC) ? TXCSRH_ISO : 0U) | TXCSRH_MODE;
    EP_CSRL0(ep) = ((EP_CSRL0(ep) & TXCSRL_TXRDY) != 0U) ? (TXCSRL_CLRDT | TXCSRL_FLUSH) : TXCSRL_CLRDT;
    MU_TXIE |= (uint16_t)(1U << ep);
  }
}

void usb_lld_disable_endpoints(USBDriver *usbp) {
  unsigned ep;
  (void)usbp;
  MU_TXIE = 1U;
  MU_RXIE = 0U;
  for (ep = 1U; ep <= USB_MAX_ENDPOINTS; ep++) {
    EP_TXMAXP(ep) = 0U;
    EP_RXMAXP(ep) = 0U;
  }
}

usbepstatus_t usb_lld_get_status_in(USBDriver *usbp, usbep_t ep) {
  if (ep == 0U) { return EP_STATUS_ACTIVE; }
  if (usbp->epc[ep] == NULL || usbp->epc[ep]->in_maxsize == 0U) { return EP_STATUS_DISABLED; }
  return ((EP_CSRL0(ep) & TXCSRL_STALL) != 0U) ? EP_STATUS_STALLED : EP_STATUS_ACTIVE;
}

usbepstatus_t usb_lld_get_status_out(USBDriver *usbp, usbep_t ep) {
  if (ep == 0U) { return EP_STATUS_ACTIVE; }
  if (usbp->epc[ep] == NULL || usbp->epc[ep]->out_maxsize == 0U) { return EP_STATUS_DISABLED; }
  return ((EP_RXCSRL(ep) & RXCSRL_STALL) != 0U) ? EP_STATUS_STALLED : EP_STATUS_ACTIVE;
}

void usb_lld_read_setup(USBDriver *usbp, usbep_t ep, uint8_t *buf) {
  (void)usbp; (void)ep;
  read_packet(0, buf, 8U);
  e0_wlength = (uint16_t)(buf[6] | ((uint16_t)buf[7] << 8));
  if (e0_wlength != 0U) {
    EP_CSRL0(0) = CSRL0_RXRDYC;
  }
  else {
    EP_CSRL0(0) = CSRL0_RXRDYC | CSRL0_DATAEND;
  }
}

void usb_lld_prepare_receive(USBDriver *usbp, usbep_t ep) { (void)usbp; (void)ep; }
void usb_lld_prepare_transmit(USBDriver *usbp, usbep_t ep) { (void)usbp; (void)ep; }

void usb_lld_start_out(USBDriver *usbp, usbep_t ep) {
  USBOutEndpointState *osp = usbp->epc[ep]->out_state;

  if (ep == 0U) {
    if (osp->rxsize == 0U) {
      e0state = E0_SETUP;
      e0_status_out_pending = true;
    }
    else {
      e0state = E0_OUT_DATA;
      return;
    }
  }
  /* A packet already waiting in the FIFO, or the deferred EP0 status, is served by the interrupt. */
  NVIC_SetPendingIRQ(USBFS0_INT_IRQn);
}

void usb_lld_start_in(USBDriver *usbp, usbep_t ep) {
  USBInEndpointState *isp = usbp->epc[ep]->in_state;

  isp->txlast = 0U;
  if (isp->txsize == 0U) {
    if (ep == 0U) {
      e0state = (e0_wlength == 0U) ? E0_IN_STATUS : E0_IN_ZLP;
      EP_CSRL0(0) = CSRL0_TXRDY | CSRL0_DATAEND;
    }
    else {
      EP_CSRL0(ep) = TXCSRL_TXRDY;
    }
    return;
  }
  in_chunk(usbp, ep);
}

void usb_lld_stall_out(USBDriver *usbp, usbep_t ep) {
  (void)usbp;
  if (ep == 0U) {
    e0state = E0_STALL;
    EP_CSRL0(0) |= (CSRL0_STALL | CSRL0_RXRDYC);
  }
  else {
    EP_RXCSRL(ep) |= RXCSRL_STALL;
  }
}

void usb_lld_stall_in(USBDriver *usbp, usbep_t ep) {
  (void)usbp;
  if (ep == 0U) {
    e0state = E0_STALL;
    EP_CSRL0(0) |= (CSRL0_STALL | CSRL0_RXRDYC);
  }
  else {
    EP_CSRL0(ep) |= TXCSRL_STALL;
  }
}

void usb_lld_clear_out(USBDriver *usbp, usbep_t ep) {
  (void)usbp;
  if (ep == 0U) { return; }
  EP_RXCSRL(ep) &= (uint8_t)~(RXCSRL_STALL | RXCSRL_STALLED);
  EP_RXCSRL(ep) |= RXCSRL_CLRDT;
}

void usb_lld_clear_in(USBDriver *usbp, usbep_t ep) {
  (void)usbp;
  if (ep == 0U) { return; }
  EP_CSRL0(ep) &= (uint8_t)~(TXCSRL_STALL | TXCSRL_STALLED);
  EP_CSRL0(ep) |= TXCSRL_CLRDT;
}

void mspm0_usb_softconn(bool on) {
  if (on) { MU_POWER |= POWER_SOFTCONN; } else { MU_POWER &= (uint8_t)~POWER_SOFTCONN; }
}

void mspm0_usb_wakeup(void) {
  MU_POWER |= POWER_RESUME;
  chThdSleepMilliseconds(10);
  MU_POWER &= (uint8_t)~POWER_RESUME;
}

uint16_t mspm0_usb_frame(void) {
  return MU_FRAME;
}

#endif /* HAL_USE_USB == TRUE */

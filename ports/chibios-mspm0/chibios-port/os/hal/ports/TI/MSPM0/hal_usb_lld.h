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
 * @file    TI/MSPM0/hal_usb_lld.h
 * @brief   MSPM0G518x USB full-speed device driver (a Mentor MUSB core behind a TI interrupt wrapper) header.
 *
 * The core is used in device mode with its on-chip PHY. Control endpoint 0 and the bulk and interrupt endpoints 1 to 7 are driven by the CPU
 * from the interrupt (no DMA). The register layout and the sequences follow the MUSB driver of CherryUSB (Apache-2.0), which was proven on
 * this chip; the ChibiOS side (transfer state, callbacks, EP0 state machine) is the HAL's.
 */
#ifndef HAL_USB_LLD_H
#define HAL_USB_LLD_H

#if (HAL_USE_USB == TRUE) || defined(__DOXYGEN__)

#include <ti/driverlib/driverlib.h>

#define USB_MAX_ENDPOINTS                   7
#define USB_EP0_STATUS_STAGE                USB_EP0_STATUS_STAGE_SW
#define USB_SET_ADDRESS_MODE                USB_LATE_SET_ADDRESS
#define USB_SET_ADDRESS_ACK_HANDLING        USB_SET_ADDRESS_ACK_SW

#if !defined(MSPM0_USB_USE_USB0) || defined(__DOXYGEN__)
#define MSPM0_USB_USE_USB0                  FALSE
#endif

#if !defined(MSPM0_USB_IRQ_PRIORITY) || defined(__DOXYGEN__)
#define MSPM0_USB_IRQ_PRIORITY              2
#endif

typedef struct {
  size_t                        txsize;     /* requested transmit size */
  size_t                        txcnt;      /* bytes sent so far */
  const uint8_t                 *txbuf;
#if (USB_USE_WAIT == TRUE) || defined(__DOXYGEN__)
  thread_reference_t            thread;
#endif
  size_t                        txlast;     /* size of the packet in the FIFO */
} USBInEndpointState;

typedef struct {
  size_t                        rxsize;     /* requested receive size */
  size_t                        rxcnt;      /* bytes received so far */
  uint8_t                       *rxbuf;
#if (USB_USE_WAIT == TRUE) || defined(__DOXYGEN__)
  thread_reference_t            thread;
#endif
} USBOutEndpointState;

typedef struct {
  uint32_t                      ep_mode;
  usbepcallback_t               setup_cb;
  usbepcallback_t               in_cb;
  usbepcallback_t               out_cb;
  uint16_t                      in_maxsize;
  uint16_t                      out_maxsize;
  USBInEndpointState            *in_state;
  USBOutEndpointState           *out_state;
} USBEndpointConfig;

typedef struct {
  usbeventcb_t                  event_cb;
  usbgetdescriptor_t            get_descriptor_cb;
  usbreqhandler_t               requests_hook_cb;
  usbcallback_t                 sof_cb;
} USBConfig;

struct USBDriver {
  usbstate_t                    state;
  const USBConfig               *config;
  uint16_t                      transmitting;
  uint16_t                      receiving;
  const USBEndpointConfig       *epc[USB_MAX_ENDPOINTS + 1];
  void                          *in_params[USB_MAX_ENDPOINTS];
  void                          *out_params[USB_MAX_ENDPOINTS];
  usbep0state_t                 ep0state;
  uint8_t                       *ep0next;
  size_t                        ep0n;
  usbcallback_t                 ep0endcb;
  uint8_t                       setup[8];
  uint16_t                      status;
  uint8_t                       address;
  uint8_t                       configuration;
  usbstate_t                    saved_state;
#if defined(USB_DRIVER_EXT_FIELDS)
  USB_DRIVER_EXT_FIELDS
#endif
};

#define usb_lld_get_frame_number(usbp) mspm0_usb_frame()
#define usb_lld_get_transaction_size(usbp, ep)                              \
  ((usbp)->epc[ep]->out_state->rxcnt)
#define usb_lld_connect_bus(usbp)       mspm0_usb_softconn(true)
#define usb_lld_disconnect_bus(usbp)    mspm0_usb_softconn(false)
#define usb_lld_wakeup_host(usbp)       mspm0_usb_wakeup()

#if (MSPM0_USB_USE_USB0 == TRUE) && !defined(__DOXYGEN__)
extern USBDriver USBD1;
#endif

#ifdef __cplusplus
extern "C" {
#endif
  void usb_lld_init(void);
  void usb_lld_start(USBDriver *usbp);
  void usb_lld_stop(USBDriver *usbp);
  void usb_lld_reset(USBDriver *usbp);
  void usb_lld_set_address(USBDriver *usbp);
  void usb_lld_init_endpoint(USBDriver *usbp, usbep_t ep);
  void usb_lld_disable_endpoints(USBDriver *usbp);
  usbepstatus_t usb_lld_get_status_in(USBDriver *usbp, usbep_t ep);
  usbepstatus_t usb_lld_get_status_out(USBDriver *usbp, usbep_t ep);
  void usb_lld_read_setup(USBDriver *usbp, usbep_t ep, uint8_t *buf);
  void usb_lld_prepare_receive(USBDriver *usbp, usbep_t ep);
  void usb_lld_prepare_transmit(USBDriver *usbp, usbep_t ep);
  void usb_lld_start_out(USBDriver *usbp, usbep_t ep);
  void usb_lld_start_in(USBDriver *usbp, usbep_t ep);
  void usb_lld_stall_out(USBDriver *usbp, usbep_t ep);
  void usb_lld_stall_in(USBDriver *usbp, usbep_t ep);
  void usb_lld_clear_out(USBDriver *usbp, usbep_t ep);
  void usb_lld_clear_in(USBDriver *usbp, usbep_t ep);
  void mspm0_usb_softconn(bool on);
  void mspm0_usb_wakeup(void);
  uint16_t mspm0_usb_frame(void);
#ifdef __cplusplus
}
#endif

#endif /* HAL_USE_USB == TRUE */

#endif /* HAL_USB_LLD_H */

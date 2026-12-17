/* CherryUSB configuration for the LP-MSPM0G5187: device stack only, no RTOS, no log output.
 * Derived from third-party/cherryusb/cherryusb_config_template.h (device-relevant settings only). */
#ifndef CHERRYUSB_CONFIG_H
#define CHERRYUSB_CONFIG_H

#define CONFIG_USB_PRINTF(...)
#ifndef CONFIG_USB_DBG_LEVEL
#define CONFIG_USB_DBG_LEVEL USB_DBG_ERROR
#endif

#define CONFIG_USB_ALIGN_SIZE 4
#define USB_NOCACHE_RAM_SECTION

#define CONFIG_USBDEV_REQUEST_BUFFER_LEN 256
#define CONFIG_USBDEV_ADVANCE_DESC
#define CONFIG_USBDEV_MAX_BUS 1

/* MUSB device driver: endpoints 0 to 7 (the FIFO table is in port/musb/usb_glue_mspm0.c) */
#define CONFIG_USB_MUSB_EP_NUM 8

#endif

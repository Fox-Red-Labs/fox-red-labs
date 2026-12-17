// CherryUSB composite device on the LP-MSPM0G5187: CDC ACM serial port (echo with flow control)
// plus a vendor-defined HID interface that sends one 8-byte input report every 10 ms.
//   CDC: 0x81 bulk IN, 0x02 bulk OUT, 0x83 interrupt IN (notification)
//   HID: 0x84 interrupt IN, 8-byte report, bInterval 10 ms
// HID report layout: bytes 0-1 sequence number (little endian), bytes 2-3 0xC4 0xB1, bytes 4-6 sequence
// number low byte XOR 0x5A, +1, +2 (a second check), byte 7 XOR of bytes 0 to 6.
#include <stdint.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "usbd_core.h"
#include "usbd_cdc_acm.h"
#include "usbd_hid.h"

#define CDC_IN_EP  0x81
#define CDC_OUT_EP 0x02
#define CDC_INT_EP 0x83
#define HID_IN_EP  0x84

#define USBD_VID       0xCAFE
#define USBD_PID       0x4CB1
#define USBD_MAX_POWER 100

#define HID_REPORT_DESC_SIZE 22
#define HID_REPORT_LEN       8
#define HID_INTERVAL_MS      10

#ifndef RX_BUF
#define RX_BUF 64 /* bytes per OUT transfer; a transfer ends at this size or at a short packet */
#endif
#ifndef TX_CHUNK
#define TX_CHUNK 64 /* bytes per IN transfer started from the ring */
#endif
#define RING_SIZE 2048 /* power of two */

#define USB_CONFIG_SIZE (9 + CDC_ACM_DESCRIPTOR_LEN + 9 + 9 + 7)

static const uint8_t device_descriptor[] = {
    USB_DEVICE_DESCRIPTOR_INIT(USB_2_0, 0xEF, 0x02, 0x01, USBD_VID, USBD_PID, 0x0100, 0x01)
};

static const uint8_t config_descriptor[] = {
    USB_CONFIG_DESCRIPTOR_INIT(USB_CONFIG_SIZE, 0x03, 0x01, USB_CONFIG_BUS_POWERED, USBD_MAX_POWER),
    CDC_ACM_DESCRIPTOR_INIT(0x00, CDC_INT_EP, CDC_OUT_EP, CDC_IN_EP, USB_BULK_EP_MPS_FS, 0x02),
    /* HID interface 2: class 3, no boot subclass, protocol none, one interrupt IN endpoint */
    0x09, USB_DESCRIPTOR_TYPE_INTERFACE, 0x02, 0x00, 0x01, 0x03, 0x00, 0x00, 0x00,
    0x09, HID_DESCRIPTOR_TYPE_HID, 0x11, 0x01, 0x00, 0x01, 0x22, WBVAL(HID_REPORT_DESC_SIZE),
    0x07, USB_DESCRIPTOR_TYPE_ENDPOINT, HID_IN_EP, 0x03, WBVAL(HID_REPORT_LEN), HID_INTERVAL_MS
};

static const uint8_t hid_report_desc[HID_REPORT_DESC_SIZE] = {
    0x06, 0x00, 0xFF,       /* usage page: vendor defined 0xFF00 */
    0x09, 0x01,             /* usage 1 */
    0xA1, 0x01,             /* collection: application */
    0x09, 0x01,             /*   usage 1 */
    0x15, 0x00,             /*   logical minimum 0 */
    0x26, 0xFF, 0x00,       /*   logical maximum 255 */
    0x75, 0x08,             /*   report size 8 bits */
    0x95, HID_REPORT_LEN,   /*   report count 8 */
    0x81, 0x02,             /*   input (data, variable, absolute) */
    0xC0                    /* end collection */
};

static const uint8_t device_quality_descriptor[] = { USB_DEVICE_QUALIFIER_DESCRIPTOR_INIT(USB_2_0, 0xEF, 0x02, 0x01, 0x01) };

static char serial_string[9];
static const char *string_descriptors[] = {
    (const char[]){ 0x09, 0x04 },
    "Fox Red Labs",
    "CherryUSB MSPM0 CDC+HID",
    serial_string,
};

static const uint8_t *device_descriptor_callback(uint8_t speed) { (void)speed; return device_descriptor; }
static const uint8_t *config_descriptor_callback(uint8_t speed) { (void)speed; return config_descriptor; }
static const uint8_t *device_quality_descriptor_callback(uint8_t speed) { (void)speed; return device_quality_descriptor; }
static const char *string_descriptor_callback(uint8_t speed, uint8_t index)
{
    (void)speed;
    return index < (sizeof(string_descriptors) / sizeof(char *)) ? string_descriptors[index] : NULL;
}

static const struct usb_descriptor composite_descriptor = {
    .device_descriptor_callback = device_descriptor_callback,
    .config_descriptor_callback = config_descriptor_callback,
    .device_quality_descriptor_callback = device_quality_descriptor_callback,
    .other_speed_descriptor_callback = NULL,
    .string_descriptor_callback = string_descriptor_callback
};

/* ---- CDC echo: OUT callback -> ring -> IN transfer, flow controlled by the ring ---- */
static USB_MEM_ALIGNX uint8_t rx_buf[RX_BUF];
static USB_MEM_ALIGNX uint8_t tx_buf[TX_CHUNK];
static uint8_t ring[RING_SIZE];
static volatile uint32_t ring_head, ring_tail; /* head: written by the OUT callback, tail: read by the main loop */
static volatile uint8_t rx_armed, tx_busy, configured, dtr;

volatile uint32_t gFrlCycles[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu }; /* [0] usbd_initialize done, [1] configured, [2] first byte */
volatile uint32_t gStats[4];                                                 /* [0] bytes in, [1] bytes out, [2] hid reports, [3] events */
static volatile uint32_t gTicks;
void SysTick_Handler(void) { gTicks++; }

static uint32_t cycles_now(void)
{
    uint32_t t1, v, t2;
    do { t1 = gTicks; v = SysTick->VAL; t2 = gTicks; } while (t1 != t2);
    return t1 * (SysTick->LOAD + 1u) + (SysTick->LOAD - v);
}

static inline uint32_t ring_used(void) { return ring_head - ring_tail; }

static void rx_arm_if_room(void) /* call with the USB interrupt masked or from it */
{
    if (!rx_armed && configured && (RING_SIZE - ring_used()) >= RX_BUF) {
        rx_armed = 1;
        usbd_ep_start_read(0, CDC_OUT_EP, rx_buf, RX_BUF);
    }
}

void usbd_cdc_acm_bulk_out(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid; (void)ep;
    if (gFrlCycles[2] == 0xFFFFFFFFu) gFrlCycles[2] = cycles_now();
    for (uint32_t i = 0; i < nbytes; i++) ring[(ring_head + i) & (RING_SIZE - 1)] = rx_buf[i];
    ring_head += nbytes;
    gStats[0] += nbytes;
    rx_armed = 0;
    rx_arm_if_room();
}

void usbd_cdc_acm_bulk_in(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid; (void)ep; (void)nbytes;
    tx_busy = 0;
}

static struct usbd_endpoint cdc_out_ep = { .ep_addr = CDC_OUT_EP, .ep_cb = usbd_cdc_acm_bulk_out };
static struct usbd_endpoint cdc_in_ep = { .ep_addr = CDC_IN_EP, .ep_cb = usbd_cdc_acm_bulk_in };

/* ---- HID: input report every 10 ms ---- */
static USB_MEM_ALIGNX uint8_t hid_buf[HID_REPORT_LEN];
static volatile uint8_t hid_busy;
static uint16_t hid_seq;

static void hid_in_cb(uint8_t busid, uint8_t ep, uint32_t nbytes)
{
    (void)busid; (void)ep; (void)nbytes;
    hid_busy = 0;
}
static struct usbd_endpoint hid_in_ep = { .ep_addr = HID_IN_EP, .ep_cb = hid_in_cb };

void usbd_hid_get_report(uint8_t busid, uint8_t intf, uint8_t report_id, uint8_t report_type, uint8_t **data, uint32_t *len)
{
    (void)busid; (void)intf; (void)report_id; (void)report_type;
    memset(*data, 0, HID_REPORT_LEN);
    *len = HID_REPORT_LEN;
}

static void hid_send(void)
{
    uint8_t x = 0;
    hid_buf[0] = (uint8_t)hid_seq;
    hid_buf[1] = (uint8_t)(hid_seq >> 8);
    hid_buf[2] = 0xC4;
    hid_buf[3] = 0xB1;
    hid_buf[4] = (uint8_t)hid_seq ^ 0x5A;
    hid_buf[5] = hid_buf[4] + 1;
    hid_buf[6] = hid_buf[4] + 2;
    for (int i = 0; i < 7; i++) x ^= hid_buf[i];
    hid_buf[7] = x;
    hid_seq++;
    hid_busy = 1;
    usbd_ep_start_write(0, HID_IN_EP, hid_buf, HID_REPORT_LEN);
    gStats[2]++;
}

static void event_handler(uint8_t busid, uint8_t event)
{
    (void)busid;
    gStats[3]++;
    switch (event) {
        case USBD_EVENT_RESET:
        case USBD_EVENT_DISCONNECTED:
            configured = 0; rx_armed = 0; tx_busy = 0; hid_busy = 0;
            break;
        case USBD_EVENT_CONFIGURED:
            if (gFrlCycles[1] == 0xFFFFFFFFu) gFrlCycles[1] = cycles_now();
            ring_head = ring_tail = 0;
            configured = 1; rx_armed = 0; tx_busy = 0; hid_busy = 0;
            rx_arm_if_room();
            break;
        default:
            break;
    }
}

void usbd_cdc_acm_set_dtr(uint8_t busid, uint8_t intf, bool d) { (void)busid; (void)intf; dtr = d; }

static struct usbd_interface intf0, intf1, intf2;

int main(void)
{
    SYSCFG_DL_init(); /* PLL 80 MHz, USB FLL on SOF, SysTick 1 ms, LED pin */
    uint32_t id = DL_FactoryRegion_getTraceID();
    for (int i = 0; i < 8; i++) serial_string[i] = "0123456789ABCDEF"[(id >> (28 - 4 * i)) & 0xF];
    serial_string[8] = 0;

    usbd_desc_register(0, &composite_descriptor);
    usbd_add_interface(0, usbd_cdc_acm_init_intf(0, &intf0));
    usbd_add_interface(0, usbd_cdc_acm_init_intf(0, &intf1));
    usbd_add_interface(0, usbd_hid_init_intf(0, &intf2, hid_report_desc, HID_REPORT_DESC_SIZE));
    usbd_add_endpoint(0, &cdc_out_ep);
    usbd_add_endpoint(0, &cdc_in_ep);
    usbd_add_endpoint(0, &hid_in_ep);
    usbd_initialize(0, USBFS0_BASE + USB_REGISTERS_OFS, event_handler);
    gFrlCycles[0] = cycles_now();

    uint32_t hid_t0 = 0, led_t0 = 0;
    while (1) {
        if (configured && !tx_busy && ring_used()) {
            uint32_t n = ring_used();
            if (n > TX_CHUNK) n = TX_CHUNK;
            for (uint32_t i = 0; i < n; i++) tx_buf[i] = ring[(ring_tail + i) & (RING_SIZE - 1)];
            ring_tail += n;
            tx_busy = 1;
            gStats[1] += n;
            __disable_irq(); /* the stack's endpoint code is not re-entrant: keep the USB interrupt out */
            usbd_ep_start_write(0, CDC_IN_EP, tx_buf, n);
            __enable_irq();
        }
        if (configured) {
            __disable_irq();
            rx_arm_if_room();
            __enable_irq();
        }
        if (configured && !hid_busy && (gTicks - hid_t0) >= HID_INTERVAL_MS) {
            hid_t0 = gTicks;
            __disable_irq();
            hid_send();
            __enable_irq();
        }
        if (gTicks - led_t0 >= (configured ? 500u : 125u)) {
            led_t0 = gTicks;
            DL_GPIO_togglePins(GPIO_LED_PORT, GPIO_LED_GREEN_PIN);
        }
    }
}

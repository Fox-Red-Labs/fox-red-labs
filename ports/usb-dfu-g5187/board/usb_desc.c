// USB descriptors. FRL_BOOT: one DFU-mode interface (alt 0 = application region), product id 0x4011.
// Application: one DFU runtime interface, product id 0x4010. Same vendor id and serial string in both.
#include "tusb.h"
#include "bsp/board_api.h"
#include "layout.h"

#ifdef FRL_BOOT
#define PID FRL_USB_PID_BOOT
#define PRODUCT "FRL DFU bootloader"
// download + upload + manifestation tolerant: the host reads status until dfuIDLE; the device then resets by itself
#define DFU_ATTRS (DFU_ATTR_CAN_DOWNLOAD | DFU_ATTR_CAN_UPLOAD | DFU_ATTR_MANIFESTATION_TOLERANT)
#define ITF_LEN TUD_DFU_DESC_LEN(1)
#define ITF_DESC TUD_DFU_DESCRIPTOR(0, 1, 4, DFU_ATTRS, 1000, FRL_XFER_SIZE)
#else
#define PID FRL_USB_PID_APP
#define PRODUCT "FRL DFU application"
// the application resets the chip itself on DETACH, so it says it will detach
#define DFU_ATTRS (DFU_ATTR_CAN_DOWNLOAD | DFU_ATTR_CAN_UPLOAD | DFU_ATTR_WILL_DETACH)
#define ITF_LEN TUD_DFU_RT_DESC_LEN
#define ITF_DESC TUD_DFU_RT_DESCRIPTOR(0, 4, DFU_ATTRS, 1000, FRL_XFER_SIZE)
#endif

static tusb_desc_device_t const desc_device = {
  .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE, .bcdUSB = 0x0200,
  .bDeviceClass = 0x00, .bDeviceSubClass = 0x00, .bDeviceProtocol = 0x00, .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
  .idVendor = FRL_USB_VID, .idProduct = PID, .bcdDevice = 0x0100,
  .iManufacturer = 0x01, .iProduct = 0x02, .iSerialNumber = 0x03, .bNumConfigurations = 0x01};

uint8_t const *tud_descriptor_device_cb(void) { return (uint8_t const *) &desc_device; }

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + ITF_LEN)
static uint8_t const desc_configuration[] = {
  TUD_CONFIG_DESCRIPTOR(1, 1, 0, CONFIG_TOTAL_LEN, 0x00, 100),
  ITF_DESC};

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) { (void) index; return desc_configuration; }

static char const *string_desc_arr[] = {(const char[]){0x09, 0x04}, "Fox Red Labs", PRODUCT, NULL, "FRL application region at 0x4000"};
static uint16_t _desc_str[32 + 1];

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void) langid;
  size_t chr_count;
  if (index == 0) { memcpy(&_desc_str[1], string_desc_arr[0], 2); chr_count = 1; }
  else if (index == 3) {
    uint8_t id[4]; size_t n = board_get_unique_id(id, sizeof(id)); chr_count = 0;
    for (size_t i = 0; i < n; i++) { // hex of the chip's trace id, most significant byte first
      uint8_t b = id[n - 1 - i];
      _desc_str[1 + chr_count++] = "0123456789ABCDEF"[b >> 4];
      _desc_str[1 + chr_count++] = "0123456789ABCDEF"[b & 15];
    }
  } else {
    if (index >= sizeof(string_desc_arr) / sizeof(string_desc_arr[0])) return NULL;
    const char *str = string_desc_arr[index];
    chr_count = strlen(str); if (chr_count > 31) chr_count = 31;
    for (size_t i = 0; i < chr_count; i++) _desc_str[1 + i] = str[i];
  }
  _desc_str[0] = (uint16_t) ((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));
  return _desc_str;
}

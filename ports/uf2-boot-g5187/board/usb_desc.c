/* SPDX-License-Identifier: BSD-3-Clause */
// USB descriptors for the UF2 bootloader: one mass-storage interface (bulk OUT 3, bulk IN 3), vendor 0xCAFE product 0x4020.
#include <string.h>
#include "tusb.h"
#include "bsp/board_api.h"
#include "layout.h"

static tusb_desc_device_t const desc_device = {
  .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE, .bcdUSB = 0x0200,
  .bDeviceClass = 0x00, .bDeviceSubClass = 0x00, .bDeviceProtocol = 0x00, .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
  .idVendor = FRL_USB_VID, .idProduct = FRL_USB_PID, .bcdDevice = 0x0100,
  .iManufacturer = 0x01, .iProduct = 0x02, .iSerialNumber = 0x03, .bNumConfigurations = 0x01};
uint8_t const *tud_descriptor_device_cb(void) { return (uint8_t const *) &desc_device; }

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN)
static uint8_t const desc_configuration[] = {
  TUD_CONFIG_DESCRIPTOR(1, 1, 0, CONFIG_TOTAL_LEN, 0x00, 100),
  TUD_MSC_DESCRIPTOR(0, 4, 0x03, 0x83, 64)};
uint8_t const *tud_descriptor_configuration_cb(uint8_t index) { (void) index; return desc_configuration; }

static char const *string_desc_arr[] = {(const char[]){0x09, 0x04}, "Fox Red Labs", "MSPM0G5187 UF2 bootloader", NULL, "UF2 drive"};
static uint16_t _desc_str[32 + 1];
uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void) langid;
  size_t chr_count;
  if (index == 0) { memcpy(&_desc_str[1], string_desc_arr[0], 2); chr_count = 1; }
  else if (index == 3) {
    uint8_t id[4]; size_t n = board_get_unique_id(id, sizeof(id)); chr_count = 0;
    for (size_t i = 0; i < n; i++) {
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

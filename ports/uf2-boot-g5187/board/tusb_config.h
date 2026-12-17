/* SPDX-License-Identifier: BSD-3-Clause */
// TinyUSB configuration for the UF2 bootloader: one mass-storage interface, full speed.
#ifndef TUSB_CONFIG_H_
#define TUSB_CONFIG_H_
#ifdef __cplusplus
extern "C" {
#endif
#define BOARD_TUD_RHPORT      0
#define BOARD_TUD_MAX_SPEED   OPT_MODE_DEFAULT_SPEED
#ifndef CFG_TUSB_MCU
#error CFG_TUSB_MCU must be defined
#endif
#define CFG_TUSB_OS           OPT_OS_NONE
#define CFG_TUSB_DEBUG        0
#define CFG_TUD_ENABLED       1
#define CFG_TUD_MAX_SPEED     BOARD_TUD_MAX_SPEED
#define CFG_TUSB_MEM_SECTION
#define CFG_TUD_ENDPOINT0_SIZE   64
#define CFG_TUD_CDC              0
#define CFG_TUD_MSC              1
#define CFG_TUD_MSC_EP_BUFSIZE   512
#define CFG_TUD_HID              0
#define CFG_TUD_MIDI             0
#define CFG_TUD_VENDOR           0
#define CFG_TUD_DFU              0
#define CFG_TUD_DFU_RUNTIME      0
#ifdef __cplusplus
}
#endif
#endif

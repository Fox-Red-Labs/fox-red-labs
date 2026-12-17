// TinyUSB configuration for the DFU bootloader (BOOT=1: DFU mode) and the application (DFU runtime). Full-speed, EP0 only.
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
#define CFG_TUD_MSC              0
#define CFG_TUD_HID              0
#define CFG_TUD_MIDI             0
#define CFG_TUD_VENDOR           0
#ifdef FRL_BOOT
#define CFG_TUD_DFU              1
#define CFG_TUD_DFU_RUNTIME      0
#define CFG_TUD_DFU_XFER_BUFSIZE 1024
#else
#define CFG_TUD_DFU              0
#define CFG_TUD_DFU_RUNTIME      1
#endif
#ifdef __cplusplus
}
#endif
#endif

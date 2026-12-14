# USB device classes: HID and MSC bridges

Terms: [vocab](../../../../docs/vocab.md).

The bridges live beside the CDC one, in `../../stm32hal_on_mspm0/usb/` (that folder needs the TinyUSB port, held private). This file points there; no code is kept here.

| Class | Files in `usb/` | ST calls answered |
|---|---|---|
| CDC (existing) | `st_usbd_tinyusb.c` | `USBD_CDC_RegisterInterface`, `CDC_Transmit_FS`, `CDC_Receive_FS` |
| Custom HID and HID mouse | `st_usbd_tinyusb_hid.c`, `hid/tusb_config.h`, `test_st_hid/` | `USBD_CUSTOM_HID_RegisterInterface`, `USBD_CUSTOM_HID_SendReport`, the application's `CUSTOM_HID_OutEvent_FS`, `USBD_HID_SendReport` |
| Mass storage | `st_usbd_tinyusb_msc.c`, `msc/tusb_config.h`, `test_st_msc/` | `USBD_MSC_RegisterStorage` and the application's `STORAGE_Init_FS`, `STORAGE_GetCapacity_FS`, `STORAGE_IsReady_FS`, `STORAGE_IsWriteProtected_FS`, `STORAGE_Read_FS`, `STORAGE_Write_FS`, `STORAGE_GetMaxLun_FS`, `STORAGE_Inquirydata_FS` |

HID and MSC share `st_usbd_core.inc` (ST's `USBD_Init`, `USBD_RegisterClass`, `USBD_Start`, the descriptor callbacks and the pump, written once). One class per image, as with CDC: no composite device. Build: `usb/build_usb_class.sh hid|msc <ST USB device package> <out folder>`. **Builds only**: no image has run on a board, and the SLA0044 note in `../CORPUS-middleware.md` applies to the ST headers used.

Sizes (LP-MSPM0G5187 target, -Os): see `../logs/usb-class-builds.txt`.

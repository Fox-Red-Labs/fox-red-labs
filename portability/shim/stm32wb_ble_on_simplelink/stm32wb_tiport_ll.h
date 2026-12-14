/* LL_ calls the BLE applications make whose answer matters. The rest are the generated no-ops in stm32wb_ll_names.h. */
#ifndef STM32WB_TIPORT_LL_H
#define STM32WB_TIPORT_LL_H
/* The unique device number and the company id give the Bluetooth address the application builds when it has no OTP entry
 * (BleGetBdAddress in ST's app_ble.c). The layer answers with the chip's factory address words (st_hal_tiport.c). */
uint32_t FR_GetUDN(void);
uint32_t FR_GetDeviceID(void);
uint32_t FR_GetSTCompanyID(void);
static inline uint32_t LL_FLASH_GetUDN(void) { return FR_GetUDN(); }
static inline uint32_t LL_FLASH_GetDeviceID(void) { return FR_GetDeviceID(); }
static inline uint32_t LL_FLASH_GetSTCompanyID(void) { return FR_GetSTCompanyID(); }
#endif

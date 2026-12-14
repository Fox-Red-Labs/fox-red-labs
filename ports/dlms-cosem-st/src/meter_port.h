/* The only file that knows where the ST names come from.
 * On the Mac (METER_HOST) they come from host/st_hal_host.h; on an LP-MSPM0 board the stm32hal_on_mspm0 layer is
 * force-included by its build.sh, so nothing is included here. Everything below uses ST's own names:
 * HAL_UART_Receive/Transmit, HAL_RTC_GetTime/GetDate/SetTime/SetDate, HAL_FLASH_Unlock/Program/Lock, HAL_FLASHEx_Erase. */
#ifndef METER_PORT_H
#define METER_PORT_H
#include <stdint.h>
#include <string.h>
#ifdef METER_HOST
#include "st_hal_host.h"
#endif

/* Flash region of the meter store: METER_STORE_PAGES pages of FLASH_PAGE_SIZE bytes starting at METER_STORE_BASE.
 * Set by the build (board) or by the host build (an offset into a file). Page size comes from ST's macro. */
#ifndef METER_STORE_PAGES
#define METER_STORE_PAGES 4u
#endif

#ifdef METER_HOST
uint64_t host_flash_rd64(uint32_t addr);
#define METER_FLASH_RD64(a) host_flash_rd64(a)
#else
#define METER_FLASH_RD64(a) (*(volatile const uint64_t *)(uintptr_t)(a))   /* main flash is memory mapped */
#endif

/* Provisioned secrets: one 64-byte record in its own flash page, written once at manufacture (tools/provision_keys.py).
 * Layout, little endian: 0 "MKEY", 4 u32 version 1, 8 block cipher key (16), 24 authentication key (16), 40 u32 length of the
 * low-level secret (1 to 16), 44 secret (16, padded), 60 u32 CRC-16/CCITT-FALSE of bytes 0 to 59. Blank flash (all 0xFF) means not provisioned. */
#ifndef METER_KEYS_BASE
#ifdef METER_HOST
#define METER_KEYS_BASE (METER_STORE_PAGES * FLASH_PAGE_SIZE)    /* the page after the log in the host's flash image */
#else
#define METER_KEYS_BASE 0x0001EC00u                              /* the page before the log, on a 128 kB part; L2228 build passes 0x3EC00 */
#endif
#endif

extern UART_HandleTypeDef *meter_uart;   /* set by main() before meter_init() */
extern RTC_HandleTypeDef  *meter_rtc;

uint32_t meter_epoch(void);                /* UTC seconds since 1970 from HAL_RTC_GetTime + HAL_RTC_GetDate */
void     meter_set_epoch(uint32_t epoch);  /* HAL_RTC_SetTime + HAL_RTC_SetDate */
#endif

/* The small part of ST's HAL that the meter uses, for a native build on the Mac: same names, same types, same
 * argument order as the ST headers and as the stm32hal_on_mspm0 layer. Not a general HAL. */
#ifndef ST_HAL_HOST_H
#define ST_HAL_HOST_H
#include <stdint.h>
typedef enum { HAL_OK = 0, HAL_ERROR = 1, HAL_BUSY = 2, HAL_TIMEOUT = 3 } HAL_StatusTypeDef;
uint32_t HAL_GetTick(void);

typedef struct { void *Instance; int fd; } UART_HandleTypeDef;
HAL_StatusTypeDef HAL_UART_Transmit(UART_HandleTypeDef *h, const uint8_t *d, uint16_t n, uint32_t timeout);
HAL_StatusTypeDef HAL_UART_Receive(UART_HandleTypeDef *h, uint8_t *d, uint16_t n, uint32_t timeout);

typedef struct { uint8_t Hours, Minutes, Seconds, TimeFormat; uint32_t SubSeconds, SecondFraction, DayLightSaving, StoreOperation; } RTC_TimeTypeDef;
typedef struct { uint8_t WeekDay, Month, Date, Year; } RTC_DateTypeDef;
typedef struct { void *Instance; } RTC_HandleTypeDef;
#define RTC_FORMAT_BIN 0u
HAL_StatusTypeDef HAL_RTC_SetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, uint32_t fmt);
HAL_StatusTypeDef HAL_RTC_GetTime(RTC_HandleTypeDef *h, RTC_TimeTypeDef *t, uint32_t fmt);
HAL_StatusTypeDef HAL_RTC_SetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *d, uint32_t fmt);
HAL_StatusTypeDef HAL_RTC_GetDate(RTC_HandleTypeDef *h, RTC_DateTypeDef *d, uint32_t fmt);

#define FLASH_BASE 0x00000000u
#define FLASH_PAGE_SIZE 1024u
#define FLASH_TYPEERASE_PAGES 0u
#define FLASH_TYPEPROGRAM_DOUBLEWORD 3u
typedef struct { uint32_t TypeErase, Banks, Page, NbPages; } FLASH_EraseInitTypeDef;
HAL_StatusTypeDef HAL_FLASH_Unlock(void);
HAL_StatusTypeDef HAL_FLASH_Lock(void);
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *pageError);
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t addr, uint64_t data);

/* host only */
int host_flash_open(const char *file, uint32_t bytes);   /* file-backed image, 0xFF when new */
extern uint32_t host_flash_programs, host_flash_erases;
#endif

/* Wear-levelled record log in flash, written only through ST's HAL_FLASH_* calls.
 * A record is 16 bytes (two 64-bit doublewords, the unit HAL_FLASH_Program writes on ST G0 and L4). The second
 * doubleword is written last and holds the tag and a CRC-16 over the first, so a record cut short by a power
 * loss reads back as invalid and is skipped. Pages are used as a ring: when the page after the write point is
 * needed it is erased first, which drops the oldest page of records. */
#ifndef METER_STORE_H
#define METER_STORE_H
#include <stdint.h>
enum { REC_LOAD = 1, REC_STATE = 2 };
typedef struct { uint8_t type; uint32_t seq, a, b; } meter_rec_t;   /* a, b: payload words */

int  store_init(uint32_t base_addr);          /* scan, find the write point and the newest records; 0 = ok */
int  store_append(uint8_t type, uint32_t a, uint32_t b);
uint32_t store_count(uint8_t type);           /* valid records of that type currently in the ring */
int  store_get(uint8_t type, uint32_t index, meter_rec_t *out);   /* index 0 = oldest */
int  store_last(uint8_t type, meter_rec_t *out);                  /* newest of that type; 0 = found */
#endif

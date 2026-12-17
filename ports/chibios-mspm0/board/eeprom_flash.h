/* Flash-backed EEPROM emulation for the LP-MSPM0G5187 under ChibiOS: 128 words of 32 bits in two pages of 2 kB at the top of main flash.
   Written for this port (Apache-2.0 header style of the ChibiOS demos). */
#ifndef EEPROM_FLASH_H
#define EEPROM_FLASH_H
#include <stdint.h>
#include <stdbool.h>
#define EE_WORDS        128U            /* virtual addresses 0..127; a page holds 255 records, so at most half of a page is live data */
#define EE_BASE         0x0001F000U     /* two pages of 2 kB: 0x1F000 and 0x1F800 */
#define EE_PAGE_SIZE    2048U
#define EE_ERASED       0xFFFFFFFFU     /* value of an address never written */
typedef struct { uint32_t erases, programs, swaps, bad_records, torn, active, seq, used; } ee_stats_t;
extern ee_stats_t ee_stats;
void     ee_init(void);                 /* scan both pages, pick the newest valid one, format if none, load the RAM copy */
uint32_t ee_read(uint32_t addr);        /* from the RAM copy */
uint32_t ee_read_flash(uint32_t addr);  /* scans the active page in flash, newest valid record wins */
bool     ee_inject_torn(uint8_t ecc);          /* test aid: leaves one uncorrectable word in the next free slot */
extern volatile uint32_t ee_ded_count;
bool     ee_write(uint32_t addr, uint32_t value);  /* false on a flash command failure */
#endif

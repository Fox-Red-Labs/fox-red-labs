/* Flash rows for the STM32 HAL layer on the LP-MSPM0G3519: ST's HAL_FLASH_Unlock/Program/Lock and HAL_FLASHEx_Erase with page numbers, and an
   EEPROM-emulation pattern (two pages, 64-bit records, page transfer when full) written only with those calls. Uses flash 0x70000 to 0x74FFF, free on this board.
   One line per row: "F<n> <row> PASS|FAIL <detail>".
   BOARD=mspm0g3519 build.sh flash_g3519 boards/mspm0g3519/selftest.syscfg test/flash_g3519.c -DUSE_HAL_DRIVER */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "stm32_hal_boot.h"

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
static char line[420];
#define REPORT(n, row, ok, ...) do { int l = snprintf(line, sizeof line, "F%d %s %s ", n, row, (ok) ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)

#define PAGE(a) (((a) - FLASH_BASE) / FLASH_PAGE_SIZE)          /* ST's GetPage() */
#define W32(a) (*(volatile uint32_t *)(a))
static HAL_StatusTypeDef erase_pages(uint32_t first, uint32_t n, uint32_t *err) {
  FLASH_EraseInitTypeDef e = { FLASH_TYPEERASE_PAGES, FLASH_BANK_1, first, n };
  HAL_FLASH_Unlock(); HAL_StatusTypeDef s = HAL_FLASHEx_Erase(&e, err); HAL_FLASH_Lock(); return s;
}
static int blank(uint32_t a, uint32_t bytes) { for (uint32_t i = 0; i < bytes; i += 4) if (W32(a + i) != 0xFFFFFFFFu) return 0; return 1; }

/* ---- EEPROM emulation: two pages; a page holds two status doublewords (receiving, valid: each is programmed once, because a doubleword cannot be programmed twice) and 126 records of (virtual address, data) with the complement for a check ---- */
#define EE_P0 0x74000u
#define EE_P1 0x74400u
#define EE_VALID 0x0000AAAAu                                     /* status word low half; erased reads 0xFFFFFFFF; "receiving" 0x0000EEEE */
#define EE_RECV  0x0000EEEEu
#define EE_SLOTS ((FLASH_PAGE_SIZE / 8u) - 2u)
static uint32_t ee_active, ee_erases;
static uint32_t ee_status(uint32_t p) { return W32(p + 8u); }
static HAL_StatusTypeDef ee_write_dw(uint32_t addr, uint32_t lo, uint32_t hi) { HAL_FLASH_Unlock(); HAL_StatusTypeDef s = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr, ((uint64_t)hi << 32) | lo); HAL_FLASH_Lock(); return s; }
static HAL_StatusTypeDef ee_erase(uint32_t p) { uint32_t pe; ee_erases++; return erase_pages(PAGE(p), 1, &pe); }
static int ee_find_free(uint32_t p) { for (uint32_t i = 0; i < EE_SLOTS; i++) if (W32(p + 16u + i * 8u) == 0xFFFFFFFFu && W32(p + 20u + i * 8u) == 0xFFFFFFFFu) return (int)i; return -1; }
static int ee_read(uint16_t var, uint16_t *val) {
  int found = 0;
  for (uint32_t i = 0; i < EE_SLOTS; i++) {
    uint32_t lo = W32(ee_active + 16u + i * 8u), hi = W32(ee_active + 20u + i * 8u);
    if (lo == 0xFFFFFFFFu) break;
    if (hi == ~lo && (lo >> 16) == var) { *val = (uint16_t)lo; found = 1; }
  }
  return found;
}
static HAL_StatusTypeDef ee_transfer(uint16_t var, uint16_t val) {                          /* page full: copy the latest value of every variable (and the new one), then retire the old page */
  uint32_t from = ee_active, to = from == EE_P0 ? EE_P1 : EE_P0; uint16_t v;
  if (ee_erase(to) != HAL_OK) return HAL_ERROR;
  if (ee_write_dw(to, EE_RECV, 0) != HAL_OK) return HAL_ERROR;
  uint32_t n = 0; ee_active = from;
  for (uint16_t k = 0; k < 8; k++) {
    uint16_t cur; int have = (k == var) ? (cur = val, 1) : ee_read(k, &cur);
    if (!have) continue;
    uint32_t lo = ((uint32_t)k << 16) | cur;
    if (ee_write_dw(to + 16u + n * 8u, lo, ~lo) != HAL_OK) return HAL_ERROR; n++;
  }
  (void)v;
  if (ee_write_dw(to + 8u, EE_VALID, 0) != HAL_OK) return HAL_ERROR;                         /* the new page becomes valid: the commit point */
  if (ee_erase(from) != HAL_OK) return HAL_ERROR;
  ee_active = to; return HAL_OK;
}
static HAL_StatusTypeDef ee_write(uint16_t var, uint16_t val) {
  int i = ee_find_free(ee_active);
  if (i < 0) return ee_transfer(var, val);
  uint32_t lo = ((uint32_t)var << 16) | val; return ee_write_dw(ee_active + 16u + (uint32_t)i * 8u, lo, ~lo);
}
static int ee_init(void) {                                                               /* what a reset does: find the valid page from flash alone */
  uint32_t s0 = ee_status(EE_P0), s1 = ee_status(EE_P1);
  if (s0 == EE_VALID) ee_active = EE_P0; else if (s1 == EE_VALID) ee_active = EE_P1;
  else { if (ee_erase(EE_P0) != HAL_OK || ee_write_dw(EE_P0 + 8u, EE_VALID, 0) != HAL_OK) return 0; ee_active = EE_P0; }
  return 1;
}

int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  snprintf(line, sizeof line, "\r\nBOOT stm32-hal-flash FLASH_PAGE_SIZE %u FLASH_BASE 0x%x\r\n", (unsigned)FLASH_PAGE_SIZE, (unsigned)FLASH_BASE); out(line);
  uint32_t pe = 0; const uint32_t T = 0x70000u;                                           /* test area: sectors 448 to 455 */

  /* F1 page numbers are 1 kB sectors: one "page" erases 1024 bytes, two erase 2048; the neighbours stay programmed */
  { HAL_StatusTypeDef s = erase_pages(PAGE(T), 4, &pe); int ok = s == HAL_OK && blank(T, 4096);
    for (int i = 0; i < 4; i++) ee_write_dw(T + (uint32_t)i * 1024u, 0x11110000u + (uint32_t)i, 0x22220000u + (uint32_t)i);
    uint32_t t0 = HAL_GetTick(); s = erase_pages(PAGE(T) + 1, 1, &pe); uint32_t ms = HAL_GetTick() - t0;
    int one = W32(T) == 0x11110000u && blank(T + 1024u, 1024) && W32(T + 2048u) == 0x11110002u && W32(T + 3072u) == 0x11110003u;
    s |= erase_pages(PAGE(T) + 2, 2, &pe); int two = blank(T + 2048u, 2048) && W32(T) == 0x11110000u;
    REPORT(1, "erase.page_is_1kB", ok && one && two && s == HAL_OK, "FLASH_PAGE_SIZE 1024: NbPages 1 cleared 1024 bytes (%d), NbPages 2 cleared 2048 bytes (%d), first sector intact; one erase took %u ms, pageError 0x%x", one, two, (unsigned)ms, (unsigned)pe); }

  /* F2 program and read back; ECC is generated by the call; time for 128 doublewords */
  { erase_pages(PAGE(T), 2, &pe); uint32_t t0 = HAL_GetTick(); int bad = 0; HAL_FLASH_Unlock();
    for (uint32_t i = 0; i < 128; i++) if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, T + i * 8u, 0xA5A5000000000000ull | i) != HAL_OK) bad++;
    HAL_FLASH_Lock(); uint32_t ms = HAL_GetTick() - t0; int wrong = 0;
    for (uint32_t i = 0; i < 128; i++) if (W32(T + i * 8u) != i || W32(T + i * 8u + 4u) != 0xA5A50000u) wrong++;
    REPORT(2, "program.doubleword", !bad && !wrong, "128 doublewords (1024 bytes) programmed in %u ms, %d failed, %d read back wrong", (unsigned)ms, bad, wrong); }

  /* F3 what is refused: misaligned address, program over a programmed doubleword, an ST address, mass erase, a page past the end */
  { HAL_FLASH_Unlock(); HAL_StatusTypeDef a = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, T + 4u, 1);
    HAL_StatusTypeDef b = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, T, 0x00000000deadbeefull); uint32_t after = W32(T);
    HAL_StatusTypeDef c = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, 0x08008000u, 1); HAL_FLASH_Lock();
    FLASH_EraseInitTypeDef m = { FLASH_TYPEERASE_MASSERASE, FLASH_BANK_1, 0, 0 }; HAL_StatusTypeDef d = HAL_FLASHEx_Erase(&m, &pe);
    HAL_StatusTypeDef e = erase_pages(0x80000u / FLASH_PAGE_SIZE, 1, &pe);
    REPORT(3, "refusals", a == HAL_ERROR && b == HAL_ERROR && after == 0u && c == HAL_ERROR && d == HAL_ERROR && e == HAL_ERROR, "misaligned %d, program over a programmed doubleword %d, ST address 0x08008000 %d, mass erase %d, page past the end %d (1 is HAL_ERROR); the programmed word still reads 0x%08x (was 0x00000000)", (int)a, (int)b, (int)c, (int)d, (int)e, (unsigned)after); }

  /* F4 ST's GetPage arithmetic on this chip, and the bank boundary: erase and program the last sector of bank 0 and the first of bank 1 (free on this board) */
  { uint32_t lo = 0x3FC00u, hi = 0x40000u; HAL_StatusTypeDef s = erase_pages(PAGE(lo), 2, &pe);
    s |= ee_write_dw(lo + 1016u, 0x0000B0B0u, 0x0000B1B1u); s |= ee_write_dw(hi, 0x0000C0C0u, 0x0000C1C1u);
    int ok = s == HAL_OK && W32(lo + 1016u) == 0xB0B0u && W32(hi + 4u) == 0xC1C1u; erase_pages(PAGE(lo), 2, &pe);
    REPORT(4, "page_numbers_and_banks", ok && PAGE(0x70000u) == 448u && PAGE(0x7FC00u) == 511u, "GetPage(0x70000) = %u, GetPage(0x7FC00) = %u: 512 pages in 512 kB (ST G0: 64 pages of 2 kB in 128 kB); a two-page erase across 0x40000 and a doubleword in each bank worked (%d)", (unsigned)PAGE(0x70000u), (unsigned)PAGE(0x7FC00u), ok); }

  /* F5 EEPROM emulation: 4 variables, 600 writes, every change is read back; after each page transfer and after a simulated reset the values still read right */
  { erase_pages(PAGE(EE_P0), 2, &pe); ee_erases = 0; int ok = ee_init(); int bad = 0; uint16_t model[4] = {0}, v; uint32_t t0 = HAL_GetTick(); uint32_t swaps = 0, last = ee_active;
    for (uint32_t n = 0; n < 600 && ok; n++) {
      uint16_t var = (uint16_t)(n & 3u), val = (uint16_t)(n * 7u + 3u);
      if (ee_write(var, val) != HAL_OK) { bad++; break; } model[var] = val;
      if (ee_active != last) { swaps++; last = ee_active; for (int k = 0; k < 4; k++) if (!ee_read((uint16_t)k, &v) || v != model[k]) bad++; }
      if (!ee_read(var, &v) || v != val) bad++;
    }
    uint32_t ms = HAL_GetTick() - t0;
    ee_active = 0; int again = ee_init(); int after = 1; for (int k = 0; k < 4; k++) if (!ee_read((uint16_t)k, &v) || v != model[k]) after = 0;
    REPORT(5, "eeprom_emulation", ok && again && after && !bad && swaps >= 4, "600 writes of 4 variables over 2 pages of %u records: %u page transfers, %u sector erases, %d wrong reads, values right after a re-scan from flash alone (%d), %u ms", (unsigned)EE_SLOTS, (unsigned)swaps, (unsigned)ee_erases, bad, after, (unsigned)ms); }

  erase_pages(PAGE(T), 8, &pe); erase_pages(PAGE(EE_P0), 2, &pe);                          /* leave the window blank */
  /* F6 the physical bounds (FR_FLASH_CHIP_END 0x80000 here): every one of these must be refused with HAL_ERROR and error 5 (or 2 for a misaligned address) and touch nothing, and fr_app_valid
     must answer 0 for an address outside flash without reading it. A page number whose byte address wraps past 2^32 must not wrap into range. */
  { uint32_t pe2 = 0; HAL_StatusTypeDef r[7]; uint32_t er[7];
    r[0] = erase_pages(PAGE(FR_FLASH_CHIP_END), 1, &pe2); er[0] = HAL_FLASH_GetError();          /* the first page past the end */
    r[1] = erase_pages(PAGE(FR_FLASH_CHIP_END), 2, &pe2); er[1] = HAL_FLASH_GetError();           /* two pages from the end */
    r[2] = erase_pages(0x3FFFFFu, 1, &pe2); er[2] = HAL_FLASH_GetError();                        /* byte address 0xFFFFFC00, the last page of the 32-bit space */
    r[3] = erase_pages(0x400000u, 1, &pe2); er[3] = HAL_FLASH_GetError();                        /* byte address 2^32, which wraps to 0 in 32 bits: flash page 0, the running program */
    HAL_FLASH_Unlock();
    r[4] = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, FR_FLASH_CHIP_END, 0); er[4] = HAL_FLASH_GetError();                 /* the doubleword just past the end */
    r[5] = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, FR_FLASH_CHIP_END - 4u, 0); er[5] = HAL_FLASH_GetError();            /* straddles the end (and is misaligned) */
    r[6] = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, 0xFFFFFFF8u, 0); er[6] = HAL_FLASH_GetError();                       /* the top of the address space */
    HAL_FLASH_Lock();
    int ok = 1; for (int i = 0; i < 7; i++) if (r[i] != HAL_ERROR || (er[i] != 5u && er[i] != 2u)) ok = 0;
    int v = fr_app_valid(FR_FLASH_CHIP_END) == 0 && fr_app_valid(0x20200000u) == 0 && fr_app_valid(0xFFFFFF80u) == 0 && fr_app_valid(0x00000004u) == 0;
    REPORT(6, "physical_bounds", ok && v && PAGE(0x74000u) == 464u && blank(0x74000u, 1024), "erase past end %d/%u, two pages past the end %d/%u, last page of the 32-bit space %d/%u, page 2^22 (wraps to byte 0) %d/%u; program at end %d/%u, straddling %d/%u, top of memory %d/%u (1 is HAL_ERROR; error 5 out of range, 2 misaligned); fr_app_valid of an address in SRAM, past flash, unaligned: 0 (%d)",
           (int)r[0], (unsigned)er[0], (int)r[1], (unsigned)er[1], (int)r[2], (unsigned)er[2], (int)r[3], (unsigned)er[3], (int)r[4], (unsigned)er[4], (int)r[5], (unsigned)er[5], (int)r[6], (unsigned)er[6], v); }

  out("DONE\r\n"); for (;;) { }
}

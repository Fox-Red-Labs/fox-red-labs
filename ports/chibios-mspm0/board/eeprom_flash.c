/* Flash-backed EEPROM emulation, log structured. Record = one 8-byte flash word: word0 = addr(16) | check(16), word1 = value.
   Page = header word (magic, sequence) written LAST at a swap, then records from offset 8. A page without a valid header is ignored. */
#include <string.h>
#include "ch.h"
#include "hal.h"
#include <ti/driverlib/driverlib.h>
#include "eeprom_flash.h"
#define MAGIC 0xEE50C0DEU
#define REC_MAX ((EE_PAGE_SIZE - 8U) / 8U)
ee_stats_t ee_stats;
volatile uint32_t ee_ded_count;          /* flash double-error NMIs taken (SDK hw_sysctl_mspm0g518x.h: NMIIIDX 5 = FLASHDED) */

/* A word cut off inside a program command reads back with an uncorrectable ECC error, which the chip reports as the FLASHDED non-maskable
   interrupt. The handler counts it, clears it and returns, so the read that caused it carries on and the scan can mark that record bad. */
void NMI_Handler(void) {
  if (SYSCTL->SOCLOCK.NMIRIS & SYSCTL_NMIRIS_FLASHDED_MASK) { SYSCTL->SOCLOCK.NMIICLR = SYSCTL_NMIICLR_FLASHDED_CLR; ee_ded_count++; return; }
  for (;;) { }                           /* any other NMI source: stay, as the default handler does */
}
/* Reads one 8-byte record slot; false when the read raised the flash double-error NMI (a torn word). */
static bool rd(const volatile uint32_t *r, uint32_t *w0, uint32_t *w1) {
  uint32_t c = ee_ded_count;
  *w0 = r[0]; *w1 = r[1]; __DSB(); __ISB();
  return ee_ded_count == c;
}
static uint32_t ram[EE_WORDS];
static uint32_t act, next_off;           /* active page index, offset of the next free record */

static uint32_t chk(uint32_t addr, uint32_t v) { return ((v ^ (v >> 16) ^ (addr * 0x9E37U) ^ 0xA5A5U) & 0xFFFFU); }
static const volatile uint32_t *pg(uint32_t p) { return (const volatile uint32_t *)(EE_BASE + p * EE_PAGE_SIZE); }

/* DL_FlashCTL_executeCommandFromRAM can return on the previous command's PASSED status before the new one has started; two program commands back to
   back then lose every second word (logs/eeprom-flash-probe-before.txt). Wait until the controller reports no command in progress. */
static void settle(void) {
  delay_cycles(2000);
  while (FLASHCTL->GEN.STATCMD & FLASHCTL_STATCMD_CMDINPROGRESS_MASK) { }
  delay_cycles(2000);
}
static bool flash_op_erase(uint32_t a) {
  DL_FLASHCTL_COMMAND_STATUS s;
  __disable_irq();
  DL_FlashCTL_unprotectSector(FLASHCTL, a, DL_FLASHCTL_REGION_SELECT_MAIN);
  s = DL_FlashCTL_eraseMemoryFromRAM(FLASHCTL, a, DL_FLASHCTL_COMMAND_SIZE_SECTOR);
  settle();
  __enable_irq();
  ee_stats.erases++;
  return s != DL_FLASHCTL_COMMAND_STATUS_FAILED;
}
static bool flash_op_prog(uint32_t a, uint32_t w0, uint32_t w1) {
  uint32_t d[2] = { w0, w1 };
  DL_FLASHCTL_COMMAND_STATUS s;
  __disable_irq();
  DL_FlashCTL_unprotectSector(FLASHCTL, a, DL_FLASHCTL_REGION_SELECT_MAIN);
  s = DL_FlashCTL_programMemoryFromRAM64WithECCGenerated(FLASHCTL, a, d);
  settle();
  __enable_irq();
  ee_stats.programs++;
  return s != DL_FLASHCTL_COMMAND_STATUS_FAILED;
}
static bool erase_page(uint32_t p) {
  return flash_op_erase(EE_BASE + p * EE_PAGE_SIZE) && flash_op_erase(EE_BASE + p * EE_PAGE_SIZE + 1024U);
}
static bool rec_ok(uint32_t w0, uint32_t w1, uint32_t *addr) {
  uint32_t a = w0 & 0xFFFFU;
  if (a >= EE_WORDS || (w0 >> 16) != chk(a, w1)) return false;
  *addr = a; return true;
}
static bool hdr_ok(uint32_t p, uint32_t *seq) {
  uint32_t w0, w1;
  if (!rd(pg(p), &w0, &w1)) { ee_stats.torn++; return false; }
  if (w0 != MAGIC || w1 == 0xFFFFFFFFU) return false;
  *seq = w1; return true;
}
/* Loads the page into the RAM copy; sets next_off to the first erased record slot. */
static void load(uint32_t p) {
  uint32_t i; const volatile uint32_t *r = pg(p) + 2;
  memset(ram, 0xFF, sizeof ram); ee_stats.used = 0; ee_stats.bad_records = 0; next_off = 8;
  for (i = 0; i < REC_MAX; i++, r += 2) {
    uint32_t w0, w1, a;
    if (!rd(r, &w0, &w1)) { next_off += 8; ee_stats.bad_records++; ee_stats.torn++; continue; }   /* torn word: counted, skipped, never reused */
    if (w0 == 0xFFFFFFFFU && w1 == 0xFFFFFFFFU) break;
    next_off += 8;
    if (rec_ok(w0, w1, &a)) { ram[a] = w1; ee_stats.used++; } else ee_stats.bad_records++;
  }
}
void ee_init(void) {
  uint32_t s0 = 0, s1 = 0; bool v0, v1;
  ee_stats.torn = 0; v0 = hdr_ok(0, &s0); v1 = hdr_ok(1, &s1);
  if (!v0 && !v1) { erase_page(0); flash_op_prog(EE_BASE, MAGIC, 1); act = 0; ee_stats.seq = 1; }
  else if (v0 && (!v1 || (int32_t)(s0 - s1) > 0)) { act = 0; ee_stats.seq = s0; }
  else { act = 1; ee_stats.seq = s1; }
  load(act); ee_stats.active = act;
}
uint32_t ee_read(uint32_t addr) { return addr < EE_WORDS ? ram[addr] : EE_ERASED; }
uint32_t ee_read_flash(uint32_t addr) {
  uint32_t i, v = EE_ERASED, a; const volatile uint32_t *r = pg(act) + 2;
  for (i = 0; i < REC_MAX; i++, r += 2) {
    uint32_t w0, w1;
    if (!rd(r, &w0, &w1)) continue;
    if (w0 == 0xFFFFFFFFU && w1 == 0xFFFFFFFFU) break;
    if (rec_ok(w0, w1, &a) && a == addr) v = w1;
  }
  return v;
}
/* Test aid: programs the next free slot with the given (wrong) ECC byte. All-ones and all-zeros differ from any correct code in at least 4 bits between them. */
bool ee_inject_torn(uint8_t ecc) {
  uint32_t d[2] = { 0x00000002U, 0x12345678U }; uint8_t bad_ecc[8] = { ecc, 0, 0, 0, 0, 0, 0, 0 };
  DL_FLASHCTL_COMMAND_STATUS s;
  if (next_off >= EE_PAGE_SIZE) return false;
  if (ee_ded_count == 0xFFFFFFFFU) return false;
  __disable_irq();
  DL_FlashCTL_unprotectSector(FLASHCTL, EE_BASE + act * EE_PAGE_SIZE + next_off, DL_FLASHCTL_REGION_SELECT_MAIN);
  s = DL_FlashCTL_programMemoryFromRAM64WithECCManual(FLASHCTL, EE_BASE + act * EE_PAGE_SIZE + next_off, d, bad_ecc);
  __enable_irq();
  if (s == DL_FLASHCTL_COMMAND_STATUS_FAILED) return false;
  next_off += 8; return true;
}
/* Swap: erase the other page, copy the live words, write its header (the commit), then erase the old page. */
static bool swap(void) {
  uint32_t o = act ^ 1U, a, off = 8; bool ok = erase_page(o);
  for (a = 0; ok && a < EE_WORDS; a++) {
    if (ram[a] == EE_ERASED) continue;
    ok = flash_op_prog(EE_BASE + o * EE_PAGE_SIZE + off, a | (chk(a, ram[a]) << 16), ram[a]); off += 8;
  }
  if (ok) ok = flash_op_prog(EE_BASE + o * EE_PAGE_SIZE, MAGIC, ee_stats.seq + 1);
  if (!ok) return false;
  ee_stats.seq++;
#ifndef NO_OLD_ERASE
  erase_page(act);
#endif
  act = o; next_off = off; ee_stats.active = o; ee_stats.swaps++;
  return true;
}
bool ee_write(uint32_t addr, uint32_t value) {
  if (addr >= EE_WORDS || value == EE_ERASED) return false;
  if (ram[addr] == value) return true;
  if (next_off >= EE_PAGE_SIZE) { if (!swap()) return false; }
  if (!flash_op_prog(EE_BASE + act * EE_PAGE_SIZE + next_off, addr | (chk(addr, value) << 16), value)) return false;
  next_off += 8; ram[addr] = value; return true;
}
#ifdef FLASH_PROBE
#include "chprintf.h"
/* Diagnostic: programs 12 words in ascending order into page 1, then into page 0 with the pages erased first, and prints what reads back. */
void ee_probe(BaseSequentialStream *out) {
  uint32_t k, w0, w1, p;
  for (p = 1; p != 2U; p = (p == 1U) ? 0U : 2U) {
    bool e = erase_page(0) && erase_page(1);
    for (k = 0; k < 12; k++) flash_op_prog(EE_BASE + p * EE_PAGE_SIZE + 8U * k, 0x1000U + k, 0x2000U + k);
    for (k = 0; k < 12; k++) { rd(pg(p) + 2U * k, &w0, &w1); chprintf(out, "PROBE page%u +%u %08x %08x erase=%u\r\n", (unsigned)p, (unsigned)(8U * k), (unsigned)w0, (unsigned)w1, (unsigned)e); }
  }
  chprintf(out, "PROBE ded_nmi=%u\r\n", (unsigned)ee_ded_count);
}
#endif

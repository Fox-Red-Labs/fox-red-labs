/*
 * Stage 3 prerequisite: flash-backed EEPROM emulation under ChibiOS on the LP-MSPM0G5187. Each boot: load, check that everything the last boot
 * wrote is still there, then rewrite 126 words PASSES times (each with a new generation), checking each pass by scanning the flash.
 * Word 0 holds the boot count, word 1 the generation, words 2..127 hold (generation << 24) | hash24(generation, address).
 * Written for this port (Apache-2.0 header style of the ChibiOS demos).
 */
#include <string.h>
#include "ch.h"
#include "hal.h"
#include "chprintf.h"
#include <ti/driverlib/driverlib.h>
#include "ti_msp_dl_config.h"
#include "eeprom_flash.h"
#ifndef PASSES
#define PASSES 5U
#endif
#define PROCESS_STACK_SIZE 2048U
#define PSS_STR "2048"
uint8_t ch_process_stack[PROCESS_STACK_SIZE] __attribute__((aligned(8)));
int ch_main(void);
__attribute__((naked)) int main(void) {
  __asm volatile("ldr r0, =ch_process_stack + " PSS_STR "\n msr psp, r0\n movs r0, #2\n msr control, r0\n isb\n b ch_main\n");
}
static uint32_t h24(uint32_t g, uint32_t a) { uint32_t x = g * 0x9E3779B1U + a * 0x85EBCA6BU + 0x1234567U; x ^= x >> 15; x *= 0x2C1B3C6DU; x ^= x >> 12; return x & 0xFFFFFFU; }
static uint32_t val(uint32_t g, uint32_t a) { return ((g & 0xFFU) << 24) | h24(g, a); }
static const SerialConfig sdcfg = { 115200 };

int ch_main(void) {
  BaseSequentialStream *out = (BaseSequentialStream *)&SD1;
  uint32_t boots, gen, a, p, bad = 0, torn = 0, fresh, old_g, cur_g, checks = 0;
  __disable_irq(); SYSCFG_DL_init(); halInit(); chSysInit(); sdStart(&SD1, &sdcfg);
  chprintf(out, "\r\n\r\nCHIBIOS EEPROM BOOT kernel=%s pages=2x%u records_per_page=%u\r\n", CH_KERNEL_VERSION, (unsigned)EE_PAGE_SIZE, (unsigned)((EE_PAGE_SIZE - 8U) / 8U));
  chThdSleepMilliseconds(1000);   /* a debugger can halt the image here, before any flash page of the emulation is read */
#ifdef FLASH_PROBE
  { extern void ee_probe(BaseSequentialStream *); ee_probe(out); while (true) chThdSleepMilliseconds(1000); }
#endif
  ee_init();
  chprintf(out, "EE INIT active=%u seq=%u used=%u bad_records=%u torn_skipped=%u ded_nmi=%u\r\n", (unsigned)ee_stats.active, (unsigned)ee_stats.seq, (unsigned)ee_stats.used, (unsigned)ee_stats.bad_records, (unsigned)ee_stats.torn, (unsigned)ee_ded_count);
#ifdef TORN_INJECT
  { bool ok = ee_inject_torn(0xFF) && ee_inject_torn(0x00); uint32_t t0 = ee_ded_count; ee_init();
    chprintf(out, "EE INJECT ok=%u after_rescan used=%u bad_records=%u torn_skipped=%u ded_nmi=%u\r\n", (unsigned)ok, (unsigned)ee_stats.used, (unsigned)ee_stats.bad_records, (unsigned)ee_stats.torn, (unsigned)(ee_ded_count - t0)); }
#endif
  boots = ee_read(0); gen = ee_read(1); fresh = (boots == EE_ERASED || gen == EE_ERASED);
  if (fresh) { boots = 0; gen = 0; chprintf(out, "EE FRESH no earlier data\r\n"); }
  else {
    /* every word must hold a value of generation gen, or gen-1 when the last boot was cut off mid-pass; nothing else is allowed */
    old_g = gen - 1U; cur_g = gen;
    for (a = 2; a < EE_WORDS; a++) {
      uint32_t v = ee_read_flash(a); checks++;
      if (v == val(cur_g, a)) continue;
      if (v == val(old_g, a)) { torn++; continue; }
      bad++;
    }
    chprintf(out, "EE VERIFY boots=%u gen=%u words=%u wrong=%u older_generation=%u\r\n", (unsigned)boots, (unsigned)gen, (unsigned)checks, (unsigned)bad, (unsigned)torn);
  }
  if (!fresh && bad == 0 && torn == 0) chprintf(out, "EE PERSIST PASS\r\n"); else if (!fresh) chprintf(out, "EE PERSIST %s\r\n", bad ? "FAIL" : "MIXED");
  ee_write(0, boots + 1U);
  chprintf(out, "EE WRITE START passes=%u\r\n", (unsigned)PASSES);
  {
    uint32_t e0 = ee_stats.erases, p0 = ee_stats.programs, s0 = ee_stats.swaps, fail = 0;
    systime_t t0 = chVTGetSystemTimeX();
    for (p = 0; p < PASSES; p++) {
      gen++;
      if (!ee_write(1, gen)) fail++;
      for (a = 2; a < EE_WORDS; a++) if (!ee_write(a, val(gen, a))) fail++;
      for (a = 2; a < EE_WORDS; a++) if (ee_read_flash(a) != val(gen, a)) bad++;
      chprintf(out, "EE PASS %u gen=%u swaps=%u\r\n", (unsigned)(p + 1U), (unsigned)gen, (unsigned)(ee_stats.swaps - s0));
    }
    chprintf(out, "EE WRITE DONE erases=%u programs=%u swaps=%u cmd_failures=%u readback_wrong=%u ticks=%u\r\n", (unsigned)(ee_stats.erases - e0),
             (unsigned)(ee_stats.programs - p0), (unsigned)(ee_stats.swaps - s0), (unsigned)fail, (unsigned)bad, (unsigned)chVTTimeElapsedSinceX(t0));
    ee_init();   /* reload from the flash alone, as a reset would */
    for (a = 2, p = 0; a < EE_WORDS; a++) if (ee_read(a) != val(gen, a)) p++;
    chprintf(out, "EE RELOAD wrong=%u active=%u seq=%u\r\n", (unsigned)p, (unsigned)ee_stats.active, (unsigned)ee_stats.seq);
    chprintf(out, "EE RESULT %s\r\n", (bad == 0 && fail == 0 && p == 0) ? "PASS" : "FAIL");
  }
  chprintf(out, "EEPROM DONE\r\n");
  while (true) chThdSleepMilliseconds(1000);
}

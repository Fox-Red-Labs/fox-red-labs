/*
 * Demo application for the OpenBLT bootloader on the LP-MSPM0G5187. It is linked above the bootloader, with a spare word after its vector table where the
 * bootloader writes its checksum (section .blt_cs, placed by build.sh). It prints its version once a second on the probe's serial port: "OBLT-APP v<N> t=<s>".
 * Every line also carries what the bootloader left in RAM (blt_info.h): the time from the bootloader's timer start to the jump and the flash-driver
 * times of the update that preceded it. APP_VERSION and APP_PAD_KB are set by build.sh.
 */
#include <stdint.h>
#include "ti_msp_dl_config.h"
#include "blt_info.h"

#ifndef APP_VERSION
#define APP_VERSION 1
#endif

__attribute__((used, section(".blt_cs"))) static const uint32_t g_blt_checksum_slot = 0xFFFFFFFFu;

#ifdef APP_PAD_KB
__attribute__((used)) static const uint8_t g_pad[APP_PAD_KB * 1024U] = { 1 };   /* makes a bigger image for the download-time test */
#endif

static void putc_(char c) { while (DL_UART_isTXFIFOFull(UART_0_INST)) {} DL_UART_transmitData(UART_0_INST, (uint8_t)c); }
static void puts_(const char* s) { while (*s) { if (*s == '\n') putc_('\r'); putc_(*s++); } }
static void putu(unsigned long v) { char b[12]; unsigned n = 0; do { b[n++] = (char)('0' + (unsigned)(v % 10UL)); v /= 10UL; } while (v); while (n) putc_(b[--n]); }
static void kv(const char* k, unsigned long v) { putc_(' '); puts_(k); putc_('='); putu(v); }

int main(void)
{
  SYSCFG_DL_init();
  SysTick->LOAD = 0x00FFFFFFU; SysTick->VAL = 0U; SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
  volatile tBltInfo* bi = BLT_INFO;
  unsigned ok = (bi->magic == BLT_INFO_MAGIC);
  unsigned long us = CPUCLK_FREQ / 1000000UL;
  unsigned long start_us = bi->start_cyc / us, erase_n = bi->erase_n, erase_us = bi->erase_cyc / us, prog_n = bi->prog_n, prog_us = bi->prog_cyc / us;
  bi->magic = 0;
  uint32_t s = 0;
  for (;;) {                                   /* one line a second; the bootloader's numbers ride on every line, because the first line can leave before a host has the port open */
    puts_("OBLT-APP v"); putu(APP_VERSION); puts_(" t="); putu(s);
    if (ok) { kv("bl_start_us", start_us); kv("erase_n", erase_n); kv("erase_us", erase_us); kv("prog_n", prog_n); kv("prog_us", prog_us); } else puts_(" direct");
    puts_("\n");
    uint32_t t0 = SysTick->VAL & 0x00FFFFFFU, acc = 0;
    while (acc < CPUCLK_FREQ) { uint32_t v = SysTick->VAL & 0x00FFFFFFU; acc += (t0 - v) & 0x00FFFFFFU; t0 = v; }
    s++;
  }
}

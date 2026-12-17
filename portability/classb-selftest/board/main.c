/* Class B style self-tests on an LP-MSPM0 board, through the stm32hal_on_mspm0 layer. One line per test on the console:
 * "S<n> <row> PASS|FAIL <detail>" at 115200 8N1. Needs no wires. See RUN-PLAN.md for the three runs. */
#include <stdio.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#ifdef __MSPM0G5187__
#include "boards/mspm0g5187/fr_pincm.h"
#endif
#include "stl_st_names.h"

#ifndef STL_FLASH_BYTES
#define STL_FLASH_BYTES 0x2000u            /* flash range the CRC covers, from address 0: inside the image, which is about 11 kB */
#endif
#ifndef STL_CRC_SLOT
#define STL_CRC_SLOT 0x1F000u              /* two words: the learned CRC and its complement; in unused flash above the image */
#endif
#ifndef STL_EXPECT_MCLK_HZ
#define STL_EXPECT_MCLK_HZ 32000000u
#endif
#define RAM_AREA_WORDS 256u

static UART_HandleTypeDef huart = { .Instance = USART1, .Init = { 115200, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, 0, 0 } };
static uint32_t ram_area[RAM_AREA_WORDS];                       /* a RAM area nothing else uses: the full March may destroy it */
static uint32_t ram_live[64];                                   /* live data the transparent test must leave as it found it */
static uint32_t stack_guard[16];

volatile uint32_t *stl_cfg_ram_base = ram_live; uint32_t stl_cfg_ram_words = 64, stl_cfg_ram_chunk = 16;
const uint32_t *stl_cfg_flash_start = (const uint32_t *)0, *stl_cfg_flash_end = (const uint32_t *)STL_FLASH_BYTES; uint32_t stl_cfg_flash_ref, stl_cfg_flash_slice = 64;
uint32_t stl_cfg_clock_expect_hz = STL_EXPECT_MCLK_HZ, stl_cfg_clock_tol_ppm = 100000u;   /* 10 %: the reference is the internal 32 kHz oscillator */
uint32_t *stl_cfg_stack_bottom = stack_guard; uint32_t stl_cfg_stack_words = 16;
extern uint32_t stl_port_reset_cause(void);

static char line[200];
/* cycle counter from the layer's 1 ms SysTick tick: milliseconds * reload + elapsed down-count; wraps after 2^32 cycles */
static uint32_t cyc(void) { uint32_t t, v; do { t = HAL_GetTick(); v = SysTick->VAL; } while (t != HAL_GetTick()); return t * (SysTick->LOAD + 1u) + (SysTick->LOAD - v); }
static uint32_t t_cpu, t_full, t_transp, t_crc, t_clock;
static void out(const char *s) { HAL_UART_Transmit(&huart, (const uint8_t *)s, (uint16_t)strlen(s), 1000); }
#define REPORT(n, row, st, ...) do { int l = snprintf(line, sizeof line, "S%d %s %s ", n, row, (st) == STL_PASS ? "PASS" : "FAIL"); \
  l += snprintf(line + l, sizeof line - l, __VA_ARGS__); snprintf(line + l, sizeof line - l, "\r\n"); out(line); } while (0)

int main(void) {
  SYSCFG_DL_init(); HAL_Init(); HAL_UART_Init(&huart);
  snprintf(line, sizeof line, "STL boot reset_cause=%u marker=%08X\r\n", (unsigned)stl_port_reset_cause(), (unsigned)stl_wdg_marker.magic); out(line);
  stl_flow_reset();
  /* 1: watchdog first, as ST's order: the first boot arms it and never returns; the next boot reports. */
  { uint32_t was = stl_wdg_marker.magic; stl_status_t s = STL_WDGSelfTest(); REPORT(1, "wdg.reset_by_watchdog", s, "marker was %08X; reset cause %u", (unsigned)was, (unsigned)stl_port_reset_cause()); stl_flow_step(1); }
  { uint32_t c0 = cyc(); stl_status_t s = STL_StartUpCPUTest(); t_cpu = cyc() - c0; REPORT(2, "cpu.registers", s, "r0-r12 two patterns, N Z C V, PRIMASK, MSP, LR"); stl_flow_step(2); }
  { stl_status_t s = STL_FullRamMarchC(); stl_cfg_ram_base = ram_area; stl_cfg_ram_words = RAM_AREA_WORDS; uint32_t c0 = cyc(); s = STL_FullRamMarchC(); t_full = cyc() - c0; stl_cfg_ram_base = ram_live; stl_cfg_ram_words = 64;
    REPORT(3, "ram.march_c_full", s, "%u words", (unsigned)RAM_AREA_WORDS); stl_flow_step(3); }
  { for (unsigned i = 0; i < 64; i++) ram_live[i] = 0xC0DE0000u + i;
    stl_status_t s = STL_PASS; uint32_t c0 = cyc(); for (unsigned k = 0; k < 4; k++) if (STL_TranspMarchC() != STL_PASS) s = STL_FAIL; t_transp = cyc() - c0;
    for (unsigned i = 0; i < 64; i++) if (ram_live[i] != 0xC0DE0000u + i) s = STL_FAIL;
    REPORT(4, "ram.march_c_transparent", s, "64 live words in 4 chunks of 16, content intact afterwards"); stl_flow_step(4); }
  { /* the reference CRC lives in flash; the first run on a new image learns it */
    const volatile uint32_t *slot = (const volatile uint32_t *)STL_CRC_SLOT; uint32_t c0 = cyc(); uint32_t crc = stl_crc32_update(0xFFFFFFFFu, stl_cfg_flash_start, STL_FLASH_BYTES / 4u); t_crc = cyc() - c0;
    if (slot[0] == 0xFFFFFFFFu && slot[1] == 0xFFFFFFFFu) {
      HAL_FLASH_Unlock(); HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, STL_CRC_SLOT, (uint64_t)crc | ((uint64_t)~crc << 32)); HAL_FLASH_Lock();
      REPORT(5, "flash.crc32", slot[0] == crc ? STL_PASS : STL_FAIL, "LEARNED %08X over %u bytes", (unsigned)crc, (unsigned)STL_FLASH_BYTES);
    } else {
      stl_cfg_flash_ref = slot[0]; stl_status_t s; STL_FlashCrc32Init(); while ((s = STL_crc32Run()) == STL_RUNNING) { }
      REPORT(5, "flash.crc32", s, "computed %08X stored %08X over %u bytes in slices of 64 words", (unsigned)crc, (unsigned)slot[0], (unsigned)STL_FLASH_BYTES);
    }
    stl_flow_step(5);
    static uint32_t copy[64]; memcpy(copy, (const void *)stl_cfg_flash_start, sizeof copy);
    uint32_t good = stl_crc32_update(0xFFFFFFFFu, copy, 64); copy[17] ^= 0x00000400u; uint32_t bad = stl_crc32_update(0xFFFFFFFFu, copy, 64);
    REPORT(6, "flash.crc32.sees_a_flipped_bit", good != bad ? STL_PASS : STL_FAIL, "256 byte copy, one bit flipped: %08X against %08X", (unsigned)good, (unsigned)bad); stl_flow_step(6); }
  { uint32_t c0 = cyc(); uint32_t hz = stl_port_clock_hz(); t_clock = cyc() - c0; stl_status_t s = STL_MainClockTest();
    REPORT(7, "clock.mclk_against_lfclk", s, "%u Hz measured, %u expected, tolerance %u ppm", (unsigned)hz, (unsigned)STL_EXPECT_MCLK_HZ, (unsigned)stl_cfg_clock_tol_ppm); stl_flow_step(7);
    stl_status_t bad = stl_clock_judge(hz + hz / 5u, STL_EXPECT_MCLK_HZ, stl_cfg_clock_tol_ppm);
    REPORT(8, "clock.sees_a_20_percent_error", bad == STL_FAIL ? STL_PASS : STL_FAIL, "judge of %u Hz against %u says %s", (unsigned)(hz + hz / 5u), (unsigned)STL_EXPECT_MCLK_HZ, bad == STL_FAIL ? "FAIL" : "PASS"); stl_flow_step(8); }
  { stl_stack_paint(stack_guard, 16); stl_status_t s = STL_CheckStack(); stack_guard[3] = 0; stl_status_t t = STL_CheckStack(); stack_guard[3] = 0xCCCCCCCCu;
    REPORT(9, "stack.guard_pattern", (s == STL_PASS && t == STL_FAIL) ? STL_PASS : STL_FAIL, "intact reads PASS, one word changed reads FAIL"); stl_flow_step(9); }
  { /* the sum 1+2+...+9 = 45 only when every step ran once */
    stl_status_t s = stl_flow_ok(45) ? STL_PASS : STL_FAIL; REPORT(10, "flow.counter_and_inverse", s, "counter %u, expected 45", (unsigned)stl_flow); }
  out("STL done\r\n");
  { unsigned cpm = (unsigned)(FR_CPUCLK_HZ / 1000000u);   /* CPU cycles per microsecond */
    snprintf(line, sizeof line, "TIME cpu_hz=%u cpu_test_us=%u ram_full_%uwords_us=%u ram_transp_4x16words_us=%u flash_crc32_%ubytes_us=%u clock_test_us=%u (cycles/%u)\r\n", (unsigned)FR_CPUCLK_HZ, (unsigned)(t_cpu / cpm), (unsigned)RAM_AREA_WORDS, (unsigned)(t_full / cpm), (unsigned)(t_transp / cpm), (unsigned)STL_FLASH_BYTES, (unsigned)(t_crc / cpm), (unsigned)(t_clock / cpm), cpm); out(line);
    snprintf(line, sizeof line, "TIMEraw cpu=%u full=%u transp=%u crc=%u clock=%u cycles\r\n", (unsigned)t_cpu, (unsigned)t_full, (unsigned)t_transp, (unsigned)t_crc, (unsigned)t_clock); out(line); }
  for (;;) { }
}

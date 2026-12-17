/* Chip-specific part of the self-test library for the MSPM0 family: the clock reference (frequency clock counter, MCLK counted
 * over 32 periods of the 32 kHz LFCLK), the reset cause, and the watchdog through ST's IWDG calls (the layer maps them to WWDT0).
 * Include after the layer header (build.sh force-includes it). */
#include <ti/devices/msp/msp.h>
#include <ti/driverlib/driverlib.h>
#include "stl.h"

uint32_t stl_port_clock_hz(void) {
  DL_SYSCTL_setFCCPeriods(DL_SYSCTL_FCC_TRIG_CNT_32);
  DL_SYSCTL_configFCC(DL_SYSCTL_FCC_TRIG_TYPE_RISE_RISE, DL_SYSCTL_FCC_TRIG_SOURCE_LFCLK, DL_SYSCTL_FCC_CLOCK_SOURCE_MCLK);
  uint32_t guard = 0;
  DL_SYSCTL_startFCC();
  while (DL_SYSCTL_isFCCDone() == 0) { delay_cycles(977); if (++guard > 400u) return 0; }   /* 32 periods are 1 ms; give up after about 12 ms */
  return (uint32_t)(((uint64_t)DL_SYSCTL_readFCC() * 32768u) / 32u);
}

static int cause_read; static DL_SYSCTL_RESET_CAUSE cause;
/* The layer of the L2228 reads the register in a start-up constructor (it needs the cause for its low-power flags), so the register is already cleared when main runs:
   there the layer's copy is the cause. Elsewhere the register is read here, once, because reading clears it. */
extern uint32_t fr_reset_cause __attribute__((weak));
static void read_cause(void) { if (!cause_read) { cause = &fr_reset_cause ? (DL_SYSCTL_RESET_CAUSE)fr_reset_cause : DL_SYSCTL_getResetCause(); cause_read = 1; } }
uint32_t stl_port_reset_cause(void) { read_cause(); return (uint32_t)cause; }
int stl_port_reset_was_wdt(void) { read_cause(); return cause == DL_SYSCTL_RESET_CAUSE_SYSRST_WWDT0_VIOLATION; }

static IWDG_HandleTypeDef hiwdg = { .Instance = IWDG, .Init = { IWDG_PRESCALER_4, 100, IWDG_WINDOW_DISABLE } };
void stl_port_wdg_arm_short(void) { HAL_IWDG_Init(&hiwdg); }      /* 100 * 4 / 32 kHz = 12.5 ms, rounded up to the chip's next step */
void stl_port_wdg_disarm_or_feed(void) { HAL_IWDG_Refresh(&hiwdg); }

/* The watchdog reset is a boot reset. The marker of
   the watchdog test is kept in one flash page (STL_MARKER_PAGE, default the 1 kB page after the CRC slot): written before the watchdog is armed, erased by the second boot. */
#ifndef STL_MARKER_ADDR
#define STL_MARKER_ADDR 0x1F800u
#endif
void stl_port_marker_load(stl_wdg_marker_t *m) {
  const volatile uint32_t *f = (const volatile uint32_t *)(uintptr_t)STL_MARKER_ADDR;
  int set = f[0] == 0x57444754u && f[1] == ~0x57444754u;
  m->magic = set ? 0x57444754u : 0u; m->magic_inv = set ? ~0x57444754u : 0u;
}
void stl_port_marker_store(const stl_wdg_marker_t *m) {
  int set = m->magic == 0x57444754u && m->magic_inv == ~0x57444754u;
  FLASH_EraseInitTypeDef e = { FLASH_TYPEERASE_PAGES, 0, STL_MARKER_ADDR / FLASH_PAGE_SIZE, 1 }; uint32_t pe;
  HAL_FLASH_Unlock(); HAL_FLASHEx_Erase(&e, &pe);
  if (set) HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, STL_MARKER_ADDR, (uint64_t)0x57444754u | ((uint64_t)~0x57444754u << 32));
  HAL_FLASH_Lock();
}

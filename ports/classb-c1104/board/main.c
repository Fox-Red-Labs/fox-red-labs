/* Class B style self tests for the MSPM0C1104 (16 kB flash, 1 kB RAM): CPU registers, a transparent March C- on live
 * RAM, a hardware CRC-16 over the whole main flash, the clock against the 32 kHz oscillator, a stack guard and a control
 * flow counter. Results go to a RAM block (cb_res) that the host reads over SWD; the LED on PA22 lights when all pass. */
#include <stdint.h>
#include <string.h>
#include "ti_msp_dl_config.h"
#include "stl.h"

#define FLASH_BYTES   0x4000u
#define CRC_SLOT      (FLASH_BYTES - 2u)        /* last halfword of main flash holds the reference, patched into the image after the link */
#define EXPECT_HZ     24000000u
#define TOL_PPM       50000u                    /* 5 %: the reference is the internal 32 kHz oscillator */
#define LIVE_WORDS    24u

/* cb_res: [0] magic when done, [1..6] test status (1 pass, 2 fail), [7] CRC computed, [8] CRC stored, [9] measured MCLK Hz,
 * [10] FCC count, [11] pass count, [12] stack words never touched */
volatile uint32_t cb_res[16];
static uint32_t live[LIVE_WORDS];
static uint32_t guard[8];
static uint32_t chunk_cursor;

static uint16_t flash_crc(void) { return DL_CRC_calculateBlock16(CRC, 0xFFFFu, (const uint16_t *)0, (FLASH_BYTES - 2u) / 2u); }

int main(void) {
  SYSCFG_DL_init();
  uint32_t pass = 0; stl_flow_reset();
  stl_status_t s;
  s = stl_cpu_test(); cb_res[1] = s; pass += s == STL_PASS; stl_flow_step(1);

  for (unsigned i = 0; i < LIVE_WORDS; i++) live[i] = 0xC0DE0000u + i;
  s = STL_PASS; chunk_cursor = 0;
  __disable_irq();
  for (unsigned k = 0; k < 3; k++) if (stl_ram_march_c_transparent(live, LIVE_WORDS, 8, &chunk_cursor) != STL_PASS) s = STL_FAIL;
  __enable_irq();
  for (unsigned i = 0; i < LIVE_WORDS; i++) if (live[i] != 0xC0DE0000u + i) s = STL_FAIL;
  cb_res[2] = s; pass += s == STL_PASS; stl_flow_step(2);

  { uint16_t crc = flash_crc(); uint16_t ref = *(const volatile uint16_t *)CRC_SLOT;
    cb_res[7] = crc; cb_res[8] = ref; s = crc == ref ? STL_PASS : STL_FAIL; cb_res[3] = s; pass += s == STL_PASS; stl_flow_step(3);
    uint16_t cp[8]; memcpy(cp, (const void *)0, sizeof cp);                      /* a RAM copy with one bit flipped must read differently */
    uint16_t a = DL_CRC_calculateBlock16(CRC, 0xFFFFu, cp, 8); cp[3] ^= 0x0400u; uint16_t b = DL_CRC_calculateBlock16(CRC, 0xFFFFu, cp, 8);
    s = a != b ? STL_PASS : STL_FAIL; cb_res[4] = s; pass += s == STL_PASS; stl_flow_step(4); }

  { DL_SYSCTL_startFCC(); uint32_t guardn = 0; while (!DL_SYSCTL_isFCCDone()) { if (++guardn > 2000000u) break; }
    uint32_t n = DL_SYSCTL_readFCC(); uint32_t hz = (uint32_t)(((uint64_t)n * 32768u) / 32u);
    cb_res[10] = n; cb_res[9] = hz;
    stl_status_t good = stl_clock_judge(hz, EXPECT_HZ, TOL_PPM), bad = stl_clock_judge(hz + hz / 5u, EXPECT_HZ, TOL_PPM);
    s = (good == STL_PASS && bad == STL_FAIL) ? STL_PASS : STL_FAIL; cb_res[5] = s; pass += s == STL_PASS; stl_flow_step(5); }

  stl_stack_paint(guard, 8);
  { stl_status_t a = stl_stack_check(guard, 8); guard[2] = 0; stl_status_t b = stl_stack_check(guard, 8);
    s = (a == STL_PASS && b == STL_FAIL) ? STL_PASS : STL_FAIL; cb_res[6] = s; pass += s == STL_PASS; stl_flow_step(6); }

  cb_res[11] = pass; cb_res[12] = stl_flow_ok(21) ? 1u : 2u;   /* 1+2+3+4+5+6 = 21 */
  cb_res[0] = 0xC1A55B00u | (pass == 6u && cb_res[12] == 1u ? 1u : 0u);
  if (pass == 6u && cb_res[12] == 1u) DL_GPIO_clearPins(GPIO_LEDS_PORT, GPIO_LEDS_USER_LED_1_PIN);
  for (;;) { __WFI(); }
}

/* Host test for tidrv_checks.h: cc -I.. test/host_checks.c && ./a.out (or bash test/run_host_checks.sh). Each case is a bug Codex found on 2026-12-08. */
#include <stdio.h>
#include <stdlib.h>
#include "../tidrv_checks.h"
static int bad;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
int main(void) {
  uint32_t off = 99;
  /* flash: region 16 kB of 2 kB sectors = 8 pages */
  CHECK(tc_flash_erase_ok(0, 0, 1, 2048, 16384, &off) && off == 0);
  CHECK(tc_flash_erase_ok(0, 7, 1, 2048, 16384, &off) && off == 14336);
  CHECK(tc_flash_erase_ok(0, 8, 1, 2048, 16384, &off) && off == 0);        /* ST page numbers wrap into the region like addresses */
  CHECK(!tc_flash_erase_ok(0, 0, 0, 2048, 16384, &off));                   /* NbPages 0 erased sector zero before */
  CHECK(!tc_flash_erase_ok(1, 0, 1, 2048, 16384, &off));                   /* mass erase type */
  CHECK(!tc_flash_erase_ok(2, 0, 1, 2048, 16384, &off));
  CHECK(!tc_flash_erase_ok(0, 6, 3, 2048, 16384, &off));                   /* runs past the end: no wrap */
  CHECK(!tc_flash_erase_ok(0, 0, 9, 2048, 16384, &off));
  CHECK(!tc_flash_erase_ok(0, 0, 0xFFFFFFFFu, 2048, 16384, &off));
  CHECK(tc_flash_erase_ok(0, 0, 8, 2048, 16384, &off));
  CHECK(tc_flash_program_ok(8, 0, 16384) && tc_flash_program_ok(8, 16376, 16384));
  CHECK(!tc_flash_program_ok(8, 16380, 16384) && !tc_flash_program_ok(8, 4, 16384) && !tc_flash_program_ok(0, 0, 16384) && !tc_flash_program_ok(8, 16392, 16384));
  /* dma */
  CHECK(tc_dma_m2m_unit(TC_DMA_M2M, TC_DMA_PINC, TC_DMA_MINC, 0, 0, 0, 0x20000001u, 0x20000101u) == 1u);
  CHECK(tc_dma_m2m_unit(TC_DMA_M2M, TC_DMA_PINC, TC_DMA_MINC, 0, TC_DMA_PALIGN_WORD, TC_DMA_MALIGN_WORD, 0x20000000u, 0x20000100u) == 4u);
  CHECK(tc_dma_m2m_unit(TC_DMA_M2M, TC_DMA_PINC, TC_DMA_MINC, 0, TC_DMA_PALIGN_WORD, TC_DMA_MALIGN_WORD, 0x20000002u, 0x20000100u) == 0u);   /* misaligned */
  CHECK(tc_dma_m2m_unit(0x40u, TC_DMA_PINC, TC_DMA_MINC, 0, 0, 0, 0x20000000u, 0x40001000u) == 0u);       /* memory to peripheral */
  CHECK(tc_dma_m2m_unit(0u, 0, TC_DMA_MINC, 0, 0, 0, 0x40001000u, 0x20000000u) == 0u);                    /* peripheral to memory */
  CHECK(tc_dma_m2m_unit(TC_DMA_M2M, 0, TC_DMA_MINC, 0, 0, 0, 0x20000000u, 0x20000100u) == 0u);            /* fixed source */
  CHECK(tc_dma_m2m_unit(TC_DMA_M2M, TC_DMA_PINC, TC_DMA_MINC, 0x20u, 0, 0, 0x20000000u, 0x20000100u) == 0u);   /* circular */
  CHECK(tc_dma_m2m_unit(TC_DMA_M2M, TC_DMA_PINC, TC_DMA_MINC, 0, TC_DMA_PALIGN_WORD, 0, 0x20000000u, 0x20000100u) == 0u);   /* unit mismatch */
  /* wwdg: WWDG_PRESCALER_8 is 3 << 7 */
  CHECK(tc_wwdg_div(0u << 7) == 1u && tc_wwdg_div(1u << 7) == 2u && tc_wwdg_div(3u << 7) == 8u && tc_wwdg_div(7u << 7) == 128u);
  CHECK(tc_wwdg_div(8u << 7) == 0u && tc_wwdg_div(1u) == 0u && tc_wwdg_div(0x1000u) == 0u);
  /* delay chunks: UINT32_MAX ms must not collapse to zero or wrap */
  { uint64_t rem = (uint64_t)0xFFFFFFFFu + 1u, tot = 0; uint32_t us; int n = 0;
    while ((us = tc_delay_chunk_us(&rem)) != 0u) { tot += us / 1000u; n++; if (n > 100000) break; }
    CHECK(tot == (uint64_t)0xFFFFFFFFu + 1u); CHECK(n > 1); }
  { uint64_t rem = 6; CHECK(tc_delay_chunk_us(&rem) == 6000u && tc_delay_chunk_us(&rem) == 0u); }
  printf(bad ? "host_checks: %d FAILED\n" : "host_checks: all passed\n", bad);
  return bad ? 1 : 0;
}

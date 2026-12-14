/* Pure checks for the TI Drivers layer: no TI headers, so test/host_checks.c runs them on the Mac in a second (bash test/run_host_checks.sh).
 * The constants repeat ST's values; stm32_hal_tidrivers.c asserts at build time that they equal the layer's macros. */
#ifndef TIDRV_CHECKS_H
#define TIDRV_CHECKS_H
#include <stdint.h>

#define TC_TYPEERASE_PAGES 0u
#define TC_DMA_M2M 0x80u
#define TC_DMA_PINC 0x200u
#define TC_DMA_MINC 0x400u
#define TC_DMA_NORMAL 0u
#define TC_DMA_PALIGN_HALF 0x800u
#define TC_DMA_PALIGN_WORD 0x1000u
#define TC_DMA_MALIGN_HALF 0x2000u
#define TC_DMA_MALIGN_WORD 0x4000u
#define TC_WWDG_WDGTB_POS 7u

/* A page erase request, checked as a whole before any sector is touched. Pages count from the start of the flash window (ST's meaning); the NVS region
 * is regionSize bytes of sectorSize sectors and the first page maps into it the way an address does (modulo the region). Returns 1 and the first byte offset
 * when the request is a nonempty page erase whose pages all fit in the region without wrapping past its end. */
static inline int tc_flash_erase_ok(uint32_t type, uint32_t page, uint32_t nb, uint32_t sector, uint32_t region, uint32_t *off) {
  if (type != TC_TYPEERASE_PAGES || nb == 0u || sector == 0u || region < sector || (region % sector)) return 0;
  uint32_t pages = region / sector, first = page % pages;
  if (nb > pages - first) return 0;
  *off = first * sector; return 1;
}
/* A programming request: type's length (2, 4 or 8 bytes), aligned, and the whole write inside the region. */
static inline int tc_flash_program_ok(uint32_t len, uint32_t off, uint32_t region) {
  if (!len || (off & (len - 1u))) return 0;
  return off <= region && len <= region - off;
}
/* Software DMA can do one thing: a memory to memory copy, both sides incrementing, normal mode, one unit size on both sides, addresses aligned to it.
 * Returns the unit size in bytes, or 0 for anything else (a peripheral request must not become a CPU copy to a register). */
static inline uint32_t tc_dma_m2m_unit(uint32_t direction, uint32_t pinc, uint32_t minc, uint32_t mode, uint32_t palign, uint32_t malign, uint32_t src, uint32_t dst) {
  if (direction != TC_DMA_M2M || pinc != TC_DMA_PINC || minc != TC_DMA_MINC || mode != TC_DMA_NORMAL) return 0u;
  uint32_t pu = palign == TC_DMA_PALIGN_WORD ? 4u : palign == TC_DMA_PALIGN_HALF ? 2u : 1u;
  uint32_t mu = malign == TC_DMA_MALIGN_WORD ? 4u : malign == TC_DMA_MALIGN_HALF ? 2u : 1u;
  if (pu != mu || ((src | dst) & (pu - 1u))) return 0u;
  return pu;
}
/* WWDG prescaler: ST's WWDG_PRESCALER_n is the exponent in bits 9:7, so the divider is 1 shifted by it; anything above 7 is not a prescaler. */
static inline uint32_t tc_wwdg_div(uint32_t prescaler) {
  uint32_t e = prescaler >> TC_WWDG_WDGTB_POS;
  if ((prescaler & ~(7u << TC_WWDG_WDGTB_POS)) || e > 7u) return 0u;
  return 1u << e;
}
/* HAL_Delay without overflow: the wait is ms+1 ticks (ST waits at least ms), cut into pieces ClockP_usleep (32-bit microseconds) can take.
 * tc_delay_chunk returns the next piece in microseconds and takes it from *remaining_ms; 0 when done. */
#define TC_DELAY_CHUNK_MS 60000u
static inline uint32_t tc_delay_chunk_us(uint64_t *remaining_ms) {
  if (!*remaining_ms) return 0u;
  uint32_t c = *remaining_ms > TC_DELAY_CHUNK_MS ? TC_DELAY_CHUNK_MS : (uint32_t)*remaining_ms;
  *remaining_ms -= c; return c * 1000u;
}
#endif

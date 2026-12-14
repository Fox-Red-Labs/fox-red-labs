#include "stl.h"
/* Bitwise, no table: 40 bytes of flash instead of 1 kB, at about 100 cycles a word. */
uint32_t stl_crc32_update(uint32_t crc, const uint32_t *w, uint32_t n) {
  while (n--) { crc ^= *w++; for (int b = 0; b < 32; b++) crc = (crc & 0x80000000u) ? (crc << 1) ^ 0x04C11DB7u : (crc << 1); }
  return crc;
}
void stl_crc_run_init(stl_crc_run_t *r, const uint32_t *s, const uint32_t *e) { r->p = s; r->end = e; r->crc = 0xFFFFFFFFu; }
stl_status_t stl_crc_run_step(stl_crc_run_t *r, uint32_t n, uint32_t ref) {
  uint32_t left = (uint32_t)(r->end - r->p); if (n > left) n = left;
  r->crc = stl_crc32_update(r->crc, r->p, n); r->p += n;
  if (r->p < r->end) return STL_RUNNING;
  return r->crc == ref ? STL_PASS : STL_FAIL;
}

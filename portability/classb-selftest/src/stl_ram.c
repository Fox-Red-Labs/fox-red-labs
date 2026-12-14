#include "stl.h"
static volatile uint32_t *g_base;
#define MARCH_RD(i) (g_base[i])
#define MARCH_WR(i, v) (g_base[i] = (v))
#include "stl_march.inc"
stl_status_t stl_ram_march_c_full(volatile uint32_t *base, uint32_t words) { g_base = base; return march_c_range(words) ? STL_PASS : STL_FAIL; }
stl_status_t stl_ram_march_c_transparent(volatile uint32_t *base, uint32_t total, uint32_t chunk, uint32_t *cursor) {
  /* the cells of one chunk are copied to a small buffer on the stack, tested with March C-, and put back. Interrupts must be off meanwhile
   * (the caller's choice): a handler that touched the chunk would see the test pattern. */
  uint32_t save[16]; uint32_t n, i; if (chunk > 16) chunk = 16;
  if (*cursor >= total) *cursor = 0;
  n = total - *cursor < chunk ? total - *cursor : chunk;
  g_base = base + *cursor;
  for (i = 0; i < n; i++) save[i] = g_base[i];
  int ok = march_c_range(n);
  for (i = 0; i < n; i++) g_base[i] = save[i];
  *cursor += n;
  return ok ? STL_PASS : STL_FAIL;
}

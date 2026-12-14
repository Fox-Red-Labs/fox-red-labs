#include "stl.h"
stl_status_t stl_clock_judge(uint32_t measured, uint32_t expected, uint32_t tol_ppm) {
  if (measured == 0 || expected == 0) return STL_FAIL;
  uint64_t d = measured > expected ? measured - expected : expected - measured;
  return d * 1000000ull <= (uint64_t)expected * tol_ppm ? STL_PASS : STL_FAIL;
}
